import { AlertOctagon } from "lucide-react";

export default function ErrorState({ message, onRetry }: { message: string; onRetry?: () => void }) {
  return (
    <div className="notice error" role="alert">
      <AlertOctagon size={17} />
      <span>
        <b>연결 오류: </b>
        {message}
        {onRetry && <button className="text-link" onClick={onRetry}> 다시 시도</button>}
      </span>
    </div>
  );
}
