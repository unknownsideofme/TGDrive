import { CopyButton } from "@/components/CopyButton";

interface CodeRowProps {
  value: string;
  label?: string;
  isChecksum?: boolean;
}

export function CodeRow({ value, label = "Copy", isChecksum = false }: CodeRowProps) {
  return (
    <div className="code-row">
      <code className={isChecksum ? "checksum" : undefined}>{value}</code>
      <CopyButton value={value} label={label} />
    </div>
  );
}
