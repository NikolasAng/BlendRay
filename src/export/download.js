// Standalone browser file downloads (with optional host download API fallback)

let claudeDls = null;
if (typeof window !== 'undefined' && window.claude?.use) {
  window.claude.use('downloads').then((d) => { claudeDls = d; }).catch(() => {});
}

export async function saveBlob(blob, filename) {
  if (claudeDls) {
    await claudeDls.save({ filename, data: blob });
    return;
  }
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 5000);
}

export async function saveText(text, filename, mime = 'application/json') {
  const blob = new Blob([text], { type: mime });
  await saveBlob(blob, filename);
}
