#include <shop/WindowsHost.h>
#include <shop/Application.h>
#include <shop/Catalog.h>
#include <shop/HttpServer.h>
#include <shop/Ledger.h>
#include <shop/StorageSqlite.h>
#include <shop/Simulation.h>
#include <windows.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <array>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace shop {
class WindowsPlatform {
public:
    static std::filesystem::path DatabasePath();
    static std::string SessionToken();
    static std::wstring Wide(const std::string& text);
    static void Show(const std::wstring& message, UINT flags);
    static void OpenBrowser(const std::string& address);
};

class SaveLock {
private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
public:
    explicit SaveLock(const std::filesystem::path& databasePath);
    ~SaveLock();
    SaveLock(const SaveLock&) = delete;
    SaveLock& operator=(const SaveLock&) = delete;
};

std::filesystem::path WindowsPlatform::DatabasePath()
{
    std::vector<wchar_t> buffer(32768);
    auto* data = buffer.data();
    const auto length = GetModuleFileNameW(nullptr, data, 32768);
    if (length == 0 || length >= 32768) {
        throw std::runtime_error("Не удалось определить путь исполняемого файла.");
    }
    const std::filesystem::path executable(data);
    const auto directory = executable.parent_path();
    const auto database = directory / L"ShopSimulator.db";
    return database;
}

std::string WindowsPlatform::SessionToken()
{
    std::array<unsigned char, 32> bytes{};
    auto* data = bytes.data();
    const auto status = BCryptGenRandom(nullptr, data, 32, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status < 0) {
        throw std::runtime_error("Не удалось создать защищённую сессию приложения.");
    }
    const char digits[] = "0123456789abcdef";
    std::string token;
    token.reserve(64);
    for (const auto byte : bytes) {
        token += digits[byte >> 4];
        token += digits[byte & 15];
    }
    return token;
}

std::wstring WindowsPlatform::Wide(const std::string& text)
{
    const auto* data = text.c_str();
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, -1, nullptr, 0);
    if (length <= 0) {
        return L"Не удалось обработать сообщение приложения.";
    }
    std::vector<wchar_t> buffer(length);
    auto* output = buffer.data();
    const auto result = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, -1, output, length);
    if (result == 0) {
        return L"Не удалось обработать сообщение приложения.";
    }
    std::wstring wide(output);
    return wide;
}

void WindowsPlatform::Show(const std::wstring& message, UINT flags)
{
    const auto* text = message.c_str();
    MessageBoxW(nullptr, text, L"Shop Simulator", flags);
}

void WindowsPlatform::OpenBrowser(const std::string& address)
{
    const auto wide = Wide(address);
    const auto* url = wide.c_str();
    const auto result = ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
    const auto code = reinterpret_cast<INT_PTR>(result);
    if (code <= 32) {
        const auto message = L"Не удалось автоматически открыть браузер. Откройте этот адрес вручную:\n\n" + wide;
        Show(message, MB_OK | MB_ICONINFORMATION);
    }
}

SaveLock::SaveLock(const std::filesystem::path& databasePath)
{
    auto lockPath = databasePath;
    lockPath += L".lock";
    const auto* path = lockPath.c_str();
    handle_ = CreateFileW(path, GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (handle_ == INVALID_HANDLE_VALUE) {
        const auto error = GetLastError();
        if (error == ERROR_SHARING_VIOLATION) {
            throw std::runtime_error("Это сохранение уже открыто другим экземпляром Shop Simulator. Вернитесь к его вкладке в браузере.");
        }
        throw std::runtime_error("Папка приложения недоступна для записи. Перенесите exe и сохранение в доступную для записи папку.");
    }
}

SaveLock::~SaveLock()
{
    if (handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(handle_);
    }
}

int WindowsHost::Run()
{
    try {
        const auto path = WindowsPlatform::DatabasePath();
        const SaveLock lock(path);
        const auto* databaseName = path.c_str();
        const auto attributes = GetFileAttributesW(databaseName);
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0) {
            throw std::runtime_error("ShopSimulator.db имеет атрибут «Только чтение». Разрешите запись перед запуском.");
        }
        const auto initial = Catalog::InitialState();
        const auto opening = Ledger::Opening(initial);
        const auto random = Simulation::InitialRandom();
        StorageSqlite storage(path, initial, opening, random);
        Application application(storage);
        const auto token = WindowsPlatform::SessionToken();
        HttpServer server(application, token);
        const auto address = server.Start();
        WindowsPlatform::OpenBrowser(address);
        server.Wait();
        application.RequestStop();
        storage.Checkpoint();
        return 0;
    } catch (const std::exception& error) {
        const std::string message = error.what();
        const auto wide = WindowsPlatform::Wide(message);
        WindowsPlatform::Show(wide, MB_OK | MB_ICONERROR);
        return 1;
    } catch (...) {
        WindowsPlatform::Show(L"Не удалось запустить приложение. Проверьте сохранение и доступность папки для записи.", MB_OK | MB_ICONERROR);
        return 1;
    }
}
}
