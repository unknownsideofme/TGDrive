interface JsonLdProps {
  data: Record<string, unknown>;
}

/**
 * Emits JSON-LD structured data safely by escaping "<" so user/API strings
 * cannot break out of the surrounding <script> tag.
 */
export function JsonLd({ data }: JsonLdProps) {
  const json = JSON.stringify(data).replace(/</g, "\\u003c");
  return (
    <script
      type="application/ld+json"
      // Safe: serialized JSON with "<" escaped; only built from trusted server metadata.
      dangerouslySetInnerHTML={{ __html: json }}
    />
  );
}
