const rawBase = import.meta.env.VITE_API_BASE_URL;
const rawWs = import.meta.env.VITE_WS_URL;

/** "same"이면 페이지와 같은 주소의 API를 호출한다. Vercel 빌드가 이 값을 넣는다. */
export const API_BASE = rawBase === "same" ? "" : (rawBase || "http://localhost:8000");
export const USE_MOCK = import.meta.env.VITE_USE_MOCK !== "false";
export const WS_URL = rawWs === "same" ? "" : (rawWs || "ws://localhost:8000/ws/monitoring");
