import Link from "next/link";
import { ISSUES_URL, RELEASES_URL } from "@/data/site";

export function SiteFooter() {
  return (
    <footer className="site-footer">
      <div className="container footer-row">
        <span>TGDrive · MIT License</span>
        <div className="footer-links">
          <Link href="/">Overview</Link>
          <Link href="/download/">Get the App</Link>
          <Link href="/guide/">How to Use</Link>
          <a href={RELEASES_URL} target="_blank" rel="noopener noreferrer">
            Releases
          </a>
          <a href={ISSUES_URL} target="_blank" rel="noopener noreferrer">
            Issues
          </a>
        </div>
      </div>
    </footer>
  );
}
