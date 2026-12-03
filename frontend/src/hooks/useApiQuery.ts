import { useCallback, useEffect, useRef, useState } from "react";

export function useApiQuery<T>(loader: () => Promise<T>, pollMs = 0) {
  const [data, setData] = useState<T | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);
  const [tick, setTick] = useState(0);
  const hasData = useRef(false);

  const reload = useCallback(() => setTick((value) => value + 1), []);

  useEffect(() => {
    let alive = true;
    if (!hasData.current) setLoading(true);
    setError(null);
    loader()
      .then((value) => {
        if (!alive) return;
        hasData.current = true;
        setData(value);
        setLoading(false);
      })
      .catch((err: unknown) => {
        if (!alive) return;
        setError(err instanceof Error ? err.message : "요청에 실패했습니다.");
        setLoading(false);
      });
    return () => {
      alive = false;
    };
  }, [loader, tick]);

  useEffect(() => {
    if (!pollMs) return;
    const timer = window.setInterval(() => setTick((value) => value + 1), pollMs);
    return () => window.clearInterval(timer);
  }, [pollMs]);

  return { data, error, loading, reload };
}
