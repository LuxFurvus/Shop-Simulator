# Shop Simulator Project Notes

- The project root is `C:\Users\Admin\Desktop\Shop Simulator`.
- This is a Windows 11 Rider CMake project.
- Do not commit generated build directories, or Rider workspace state.

Общий план развития приложения находится в файле `C:\Users\Admin\Desktop\Shop Simulator\GENPLAN.md`.
Описание конечный характеристик приложения находится в файле `C:\Users\Admin\Desktop\Shop Simulator\TASK.md`.

Файл README.md с описанием проекта не создавай!

Структура полей в новых классах должна быть следующей:
- private поля
- protected поля
- public поля
- private методы
- protected методы
- public методы

Никогда не используй anonymous namespace. Все поля и функции должны быть полями класса: создание глобальных полей и функций запрещено!

Запрещено создавать дефолные параметры у функций.

Классы и структуры должна содержать только поля и функции. Внутри классов и струкур запрещено создавать иные классы или структуры!

Prefer named intermediate variables over nested function calls; do not call a function directly inside another function's arguments. В рамках одного выражения может вызываться не более одной функции.

# Архитектура

Архитектуру развивай в модульно-фасадной логике: внешний код обращается к модулю только через его фасад или общий интерфейс, а внутренние классы подмодуля не подключаются снаружи напрямую. Каждый новый класс должен иметь одну самостоятельную ответственность, минимальные зависимости и не протаскивать детали реализации в публичные заголовки.

# Тесты и Сборка

Сборку не выполняй.

Тесты не создавай.
