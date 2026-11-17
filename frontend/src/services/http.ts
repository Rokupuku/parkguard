import { API_BASE } from "./config";

export class ApiError extends Error {
  status: number;

  constructor(status: number, message: string) {
    super(message);
    this.name = "ApiError";
    this.status = status;
  }
}

export async function fetchJson<T>(path: string, init?: RequestInit): Promise<T> {
  let response: Response;
  try {
    response = await fetch(`${API_BASE}${path}`, {
      ...init,
      headers: {
        "Content-Type": "application/json",
        ...(init?.headers ?? {})
      }
    });
  } catch {
    throw new ApiError(0, "API 서버에 연결하지 못했습니다. 백엔드가 실행 중인지 확인하세요.");
  }
  if (!response.ok) {
    let detail = "";
    try {
      const body = await response.json() as { detail?: unknown; message?: unknown };
      if (typeof body.detail === "string") detail = body.detail;
      else if (Array.isArray(body.detail)) detail = body.detail.map((item) => JSON.stringify(item)).join(" ");
      else if (typeof body.message === "string") detail = body.message;
    } catch {
      detail = "";
    }
    throw new ApiError(response.status, detail || `API 오류: ${response.status}`);
  }
  if (response.status === 204) return undefined as T;
  return response.json() as Promise<T>;
}
