import type { MetadataRoute } from "next";

export const dynamic = "force-static";

export default function manifest(): MetadataRoute.Manifest {
  return {
    name: "TGDrive",
    short_name: "TGDrive",
    description:
      "Mount a private Telegram channel as a normal drive in macOS Finder. Free cloud storage, zero ads.",
    start_url: "/",
    display: "browser",
    background_color: "#F8F4EC",
    theme_color: "#D5E2DE",
    icons: [
      {
        src: "/assets/tgdrive-icon.svg",
        sizes: "any",
        type: "image/svg+xml",
      },
      {
        src: "/assets/apple-touch-icon.png",
        sizes: "180x180",
        type: "image/png",
      },
    ],
  };
}
