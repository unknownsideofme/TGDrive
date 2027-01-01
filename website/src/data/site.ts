export const SITE_URL = "https://tgdrive.devs.surf";
export const GITHUB_REPO = "unknownsideofme/TGDrive";
export const REPO_URL = `https://github.com/${GITHUB_REPO}`;
export const RELEASES_URL = `${REPO_URL}/releases`;
export const ISSUES_URL = `${REPO_URL}/issues`;
export const QUARANTINE_COMMAND = "xattr -dr com.apple.quarantine /Applications/TGDrive.app";

export const SPECS = [
  { label: "Operating System", value: "macOS 14 or newer" },
  { label: "Chip Support", value: "Apple Silicon (arm64)" },
  { label: "Required Driver", value: "macFUSE 5.x (both toggles on)" },
] as const;

export const HERO_FOLDERS = [
  { name: "Documents", detail: "Resume.pdf · Notes.pdf", status: "Cached" },
  { name: "Projects", detail: "TGDrive · CacheEngine", status: "Synced" },
  { name: "Photos", detail: "Trips · Screenshots", status: "On-demand" },
  { name: "Videos", detail: "demo.mp4", status: "Private" },
] as const;

export interface ArchLayer {
  id: string;
  short: string;
  title: string;
  detail: string;
  side: "left" | "right";
  segClass: string;
}

export const ARCH_LAYERS: readonly ArchLayer[] = [
  {
    id: "finder",
    short: "FSKit",
    title: "Native Finder Layer",
    detail: "macFUSE 5.x mounts directly under Finder → Locations.",
    side: "left",
    segClass: "seg-1",
  },
  {
    id: "cpp",
    short: "C++20",
    title: "Fast Core & LRU Cache",
    detail: "Virtual inodes, lazy reads, SHA-256 verification, and bounded cache.",
    side: "right",
    segClass: "seg-2",
  },
  {
    id: "sqlite",
    short: "SQLite",
    title: "Local Metadata Index",
    detail: "Folders and file mappings stay on your Mac—rename is instant.",
    side: "left",
    segClass: "seg-3",
  },
  {
    id: "mtproto",
    short: "MTProto",
    title: "Isolated Telegram Service",
    detail: "512 KB chunks, 4 parallel workers, and direct private-channel uploads.",
    side: "right",
    segClass: "seg-4",
  },
];

export const OVERVIEW_ROWS = [
  { metric: "Monthly Cost", result: "$0 / mo", baseline: "No subscription", status: "Free" },
  { metric: "Ads & Trackers", result: "0 scripts", baseline: "Zero analytics", status: "Clean" },
  { metric: "Data Destination", result: "Your Telegram", baseline: "Owner-only channel", status: "Private" },
  { metric: "Per-File Limit", result: "2 GB / 4 GB", baseline: "Standard / Premium", status: "Verified" },
  { metric: "API Credentials", result: "macOS Keychain", baseline: "Never in SQLite", status: "Local" },
  { metric: "Upload Pipeline", result: "512 KB × 4", baseline: "cryptg accelerated", status: "Active" },
] as const;

export const FLOW_STEPS = [
  {
    num: "01",
    title: "Install macFUSE 5.x",
    desc: "Enable both macFUSE and macFUSE (local) in System Settings so TGDrive appears in Finder.",
    tag: "~1 min",
  },
  {
    num: "02",
    title: "Drag TGDrive.app & Clear Quarantine",
    desc: "Copy the app to Applications and run the one-line xattr command once for ad-hoc builds.",
    tag: "Once",
  },
  {
    num: "03",
    title: "Enter Your Telegram API Keys",
    desc: "Create a free desktop app on my.telegram.org. Credentials stay in your macOS Keychain.",
    tag: "~2 min",
  },
  {
    num: "04",
    title: "Mount & Drag Files",
    desc: "Click Mount, pick default TG_DRIVE or your own private channel, and drag files like a local disk.",
    tag: "Ready",
  },
] as const;

export const PRICING_LEFT_ITEMS = [
  "Free cloud storage on your own Telegram account",
  "No ads, banners, or tracking scripts",
  "Stored only in your private channel — no sharing",
  "Native macOS Apple Silicon app (MIT License)",
] as const;

export function getPlatforms(version: string) {
  return [
    { name: "macOS (Apple Silicon)", status: `Available · ${version}`, live: true },
    { name: "Windows", status: "Coming soon", live: false },
    { name: "Android", status: "Coming soon", live: false },
    { name: "iOS", status: "Coming soon", live: false },
  ] as const;
}
