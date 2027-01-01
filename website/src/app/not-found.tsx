import Link from "next/link";

export default function NotFound() {
  return (
    <section className="page-hero">
      <div className="container">
        <h1>Page not found</h1>
        <p>That page does not exist. Head back to the TGDrive overview or download page.</p>
        <div className="btn-row">
          <Link className="btn btn-primary" href="/">
            Overview
          </Link>
          <Link className="btn btn-secondary" href="/download/">
            Get the App
          </Link>
        </div>
      </div>
    </section>
  );
}
