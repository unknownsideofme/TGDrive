"use client";

import { useState } from "react";
import Link from "next/link";
import { usePathname } from "next/navigation";
import { Menu, X } from "lucide-react";
import { REPO_URL } from "@/data/site";

function norm(path: string): string {
  if (!path) return "/";
  return path.endsWith("/") ? path : `${path}/`;
}

export function SiteHeader({ version }: { version: string }) {
  const pathname = norm(usePathname() || "/");
  const [open, setOpen] = useState(false);

  return (
    <>
      <div className="announce-bar">
        <span>{version} for Apple Silicon is available now</span>
        <Link href="/download/">Get the App →</Link>
      </div>

      <header className="site-header">
        <div className="container nav-bar">
          <nav className="nav-left" aria-label="Primary left">
            <Link className="nav-link" href="/guide/" aria-current={pathname === "/guide/" ? "page" : undefined}>
              How to Use
            </Link>
            <Link className="nav-link" href="/#architecture">
              Architecture
            </Link>
          </nav>

          <Link className="brand" href="/" onClick={() => setOpen(false)}>
            <img src="/assets/tgdrive-icon.svg" alt="" width={24} height={24} />
            <span>TGDrive</span>
          </Link>

          <nav className="nav-right" aria-label="Primary right">
            <Link className="nav-link" href="/download/" aria-current={pathname === "/download/" ? "page" : undefined}>
              Get the App
            </Link>
            <a className="nav-link" href={REPO_URL} target="_blank" rel="noopener noreferrer">
              GitHub
            </a>
          </nav>

          <button
            className="nav-toggle"
            type="button"
            aria-label="Toggle navigation"
            aria-expanded={open}
            aria-controls="mobile-nav"
            onClick={() => setOpen((prev) => !prev)}
          >
            {open ? <X size={20} aria-hidden="true" /> : <Menu size={20} aria-hidden="true" />}
          </button>
        </div>

        {open && (
          <nav id="mobile-nav" className="mobile-drawer" aria-label="Mobile navigation">
            <Link className="nav-link" href="/" onClick={() => setOpen(false)}>
              Overview
            </Link>
            <Link className="nav-link" href="/download/" onClick={() => setOpen(false)}>
              Get the App
            </Link>
            <Link className="nav-link" href="/guide/" onClick={() => setOpen(false)}>
              How to Use
            </Link>
            <a
              className="nav-link"
              href={REPO_URL}
              target="_blank"
              rel="noopener noreferrer"
              onClick={() => setOpen(false)}
            >
              GitHub
            </a>
          </nav>
        )}
      </header>
    </>
  );
}
