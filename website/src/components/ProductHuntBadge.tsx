const PH_BADGE_HREF =
  "https://www.producthunt.com/products/tgdrive?embed=true&utm_source=badge-featured&utm_medium=badge&utm_campaign=badge-tgdrive";
const PH_BADGE_IMG =
  "https://api.producthunt.com/widgets/embed-image/v1/featured.svg?post_id=1395678&theme=light&t=1798830326206";

export function ProductHuntBadge({ className = "" }: { className?: string }) {
  return (
    <div className={className ? `ph-badge-wrap ${className}` : "ph-badge-wrap"}>
      <a href={PH_BADGE_HREF} target="_blank" rel="noopener noreferrer" className="ph-badge-link">
        <img
          alt="TGDrive - Telegram Cloud Storage Mounted in macOS Finder | Product Hunt"
          width={250}
          height={54}
          src={PH_BADGE_IMG}
        />
      </a>
    </div>
  );
}
