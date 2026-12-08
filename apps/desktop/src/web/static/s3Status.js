export function formatBytes(bytes) {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KiB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MiB`;
}

export function formatElapsed(ms) {
  const seconds = Math.floor(ms / 1000);
  const minutes = Math.floor(seconds / 60);
  const pad = (value) => String(value).padStart(2, "0");
  return minutes < 60 ? `${pad(minutes)}:${pad(seconds % 60)}` :
    `${pad(Math.floor(minutes / 60))}:${pad(minutes % 60)}:${pad(seconds % 60)}`;
}

export function formatDrawingProgress(completed, total) {
  if (!total) return "";
  const count = Math.min(Math.max(completed, 0), total);
  return `${Math.floor(count / total * 100)}% · ${count} / ${total} 条`;
}

export function formatJobLabel(job) {
  return Number.isSafeInteger(job.sizeBytes) ? `${job.name} · ${formatBytes(job.sizeBytes)}` : job.name;
}
