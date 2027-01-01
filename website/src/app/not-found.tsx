import type { Metadata } from "next";
import Link from "next/link";

export const metadata: Metadata = {
  title: "Page Not Found",
  robots: { index: false, follow: false },
};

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
