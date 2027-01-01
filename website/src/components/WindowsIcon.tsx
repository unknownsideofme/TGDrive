export function WindowsIcon({ size = 16 }: { size?: number }) {
  return (
    <svg
      width={size}
      height={size}
      viewBox="0 0 24 24"
      fill="currentColor"
      aria-hidden="true"
      className="platform-icon"
    >
      <path d="M2 3.5h9v8H2v-8zm11 0h9v8h-9v-8zM2 12.5h9v8H2v-8zm11 0h9v8h-9v-8z" />
    </svg>
  );
}
