import { Link } from "react-router-dom";

export default function NotFound() {
  return (
    <section className="panel settings-panel">
      <div className="panel-heading">
        <div>
          <h3>페이지를 찾을 수 없습니다</h3>
          <p>주소가 바뀌었거나 존재하지 않는 화면입니다.</p>
        </div>
      </div>
      <Link to="/" className="button primary">대시보드로 이동</Link>
    </section>
  );
}
