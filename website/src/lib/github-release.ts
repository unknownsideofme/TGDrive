import { GITHUB_REPO, RELEASES_URL } from "@/data/site";

export interface ReleaseAsset {
  name: string;
  label: string;
  sizeBytes: number;
  sizeLabel: string;
  url: string;
  sha256: string | null;
}

export interface ReleaseInfo {
  version: string;
  tagUrl: string;
  dmg: ReleaseAsset;
  zip: ReleaseAsset;
}

interface GitHubAsset {
  name?: unknown;
  size?: unknown;
  digest?: unknown;
  browser_download_url?: unknown;
}

interface GitHubReleaseResponse {
  tag_name?: unknown;
  html_url?: unknown;
  assets?: unknown;
}

const ALLOWED_URL_PREFIX = `https://github.com/${GITHUB_REPO}/releases/`;

function isSafeReleaseUrl(value: unknown): value is string {
  return typeof value === "string" && value.startsWith(ALLOWED_URL_PREFIX);
}

function formatMb(bytes: number): string {
  if (!Number.isFinite(bytes) || bytes <= 0) return "GitHub";
  return `${Math.round(bytes / (1024 * 1024))} MB`;
}

function parseSha256(digest: unknown): string | null {
  if (typeof digest !== "string") return null;
  const raw = digest.startsWith("sha256:") ? digest.slice(7) : digest;
  return /^[a-f0-9]{64}$/i.test(raw) ? raw.toLowerCase() : null;
}

function fallbackAsset(name: string, label: string): ReleaseAsset {
  return {
    name,
    label,
    sizeBytes: 0,
    sizeLabel: "Latest",
    url: RELEASES_URL,
    sha256: null,
  };
}

function toReleaseAsset(
  assets: GitHubAsset[],
  matchExt: ".dmg" | ".zip",
  label: string
): ReleaseAsset {
  const found = assets.find(
    (a) => typeof a.name === "string" && a.name.toLowerCase().endsWith(matchExt)
  );
  if (!found || !isSafeReleaseUrl(found.browser_download_url)) {
    return fallbackAsset(`TGDrive-macos-arm64${matchExt}`, label);
  }
  const sizeBytes = typeof found.size === "number" ? found.size : 0;
  return {
    name: String(found.name),
    label,
    sizeBytes,
    sizeLabel: formatMb(sizeBytes),
    url: found.browser_download_url,
    sha256: parseSha256(found.digest),
  };
}

let cachedPromise: Promise<ReleaseInfo> | null = null;

/**
 * Fetches the latest TGDrive release directly from the GitHub Releases API
 * once per build (memoized across all statically exported routes).
 */
export function getLatestRelease(): Promise<ReleaseInfo> {
  if (cachedPromise) return cachedPromise;

  cachedPromise = (async (): Promise<ReleaseInfo> => {
    const headers: Record<string, string> = {
      Accept: "application/vnd.github+json",
      "X-GitHub-Api-Version": "2022-11-28",
      "User-Agent": "tgdrive-website-build",
    };
    if (process.env.GITHUB_TOKEN) {
      headers.Authorization = `Bearer ${process.env.GITHUB_TOKEN}`;
    }

    const res = await fetch(
      `https://api.github.com/repos/${GITHUB_REPO}/releases/latest`,
      { headers, next: { revalidate: 3600 } }
    );
    if (!res.ok) {
      throw new Error(`GitHub Releases API returned ${res.status}`);
    }

    const data = (await res.json()) as GitHubReleaseResponse;
    if (typeof data.tag_name !== "string" || !data.tag_name.trim()) {
      throw new Error("GitHub Releases API response missing tag_name");
    }
    const assets = Array.isArray(data.assets) ? (data.assets as GitHubAsset[]) : [];

    return {
      version: data.tag_name.trim(),
      tagUrl: isSafeReleaseUrl(data.html_url) ? data.html_url : RELEASES_URL,
      dmg: toReleaseAsset(assets, ".dmg", "macOS Disk Image (.dmg)"),
      zip: toReleaseAsset(assets, ".zip", "macOS Archive (.zip)"),
    };
  })();

  return cachedPromise;
}
