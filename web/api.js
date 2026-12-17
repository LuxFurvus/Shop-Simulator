export class ApiError extends Error {
  definite;
  code;

  constructor(message, definite, code) {
    super(message);
    this.name = "ApiError";
    this.definite = definite;
    this.code = code;
  }
}

export class ApiClient {
  #token;
  #pointId = 1;

  async #request(path, method, payload) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 15000);
    const options = { method, signal: controller.signal, credentials: "same-origin", cache: "no-store", headers: {} };
    if (method === "POST") {
      options.headers["Content-Type"] = "application/json";
      options.headers["X-Session-Token"] = this.#token;
      options.body = JSON.stringify(payload);
    }
    try {
      const response = await fetch(path, options);
      const body = await response.json();
      if (response.ok || body.state) {
        return body;
      }
      const definite = response.status >= 400 && response.status < 500;
      const message = body.message || "Сервер не смог обработать запрос.";
      throw new ApiError(message, definite, body.code);
    } catch (error) {
      if (error instanceof ApiError) {
        throw error;
      }
      throw new ApiError("Нет подтверждения от приложения. Проверьте, что оно запущено. Повтор запроса безопасен: действие не будет проведено дважды.", false, "connection");
    } finally {
      clearTimeout(timer);
    }
  }

  constructor(token) {
    this.#token = token;
  }

  setPointId(pointId) { this.#pointId = pointId; }

  state() {
    return this.query("/api/state", { pointId: this.#pointId });
  }

  operations() {
    return this.#request("/api/operations", "GET", null);
  }

  query(path, values) {
    const scoped = path === "/api/products" || path === "/api/automation" || path.startsWith("/api/days/");
    const queryValues = scoped ? { pointId: this.#pointId, ...values } : values;
    const parameters = new URLSearchParams(queryValues);
    const query = parameters.toString();
    const url = query ? `${path}?${query}` : path;
    return this.#request(url, "GET", null);
  }

  trade(path, command) {
    return this.#request(path, "POST", command);
  }

  exit() {
    return this.#request("/api/exit", "POST", {});
  }
}
