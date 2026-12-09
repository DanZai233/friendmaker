import { formatBytes } from "./s3Status.js";

export function capacityIssue(library, name, sizeBytes) {
  if (library && library.jobs.length >= library.maxJobs && !library.jobs.some((job) => job.name === name)) {
    return "drawing_limit";
  }
  if (Number.isSafeInteger(library?.storage?.freeBytes) && library.storage.freeBytes < sizeBytes) {
    return "storage_full";
  }
}

export function uploadCapacityIssue(error) {
  if (error?.code === "drawing_limit" || error?.code === "storage_full") return error.code;
  if (/^The device holds up to \d+ drawings\./u.test(error?.message ?? "")) return "drawing_limit";
}

export function capacityMessage(issue) {
  return issue === "drawing_limit" ? "板内图纸已达到张数上限。" : "板内剩余空间不足。";
}

export function showCleanup(getJobs, perform, { issue, pendingSize } = {}) {
  if (document.querySelector(".s3-cleanup[open]")) return;
  const hasUpload = Number.isSafeInteger(pendingSize);
  const dialog = document.createElement("dialog");
  dialog.className = "s3-cleanup";
  dialog.setAttribute("aria-labelledby", "s3-cleanup-title");
  dialog.innerHTML = `
    <h2 id="s3-cleanup-title">清理板内图纸</h2>
    <p data-instructions></p>
    <form>
      <div class="cleanup-files" data-files></div>
      <p data-selected></p>
      <p data-result role="status"></p>
      <div class="cleanup-actions">
        <button type="button" data-cancel autofocus>取消</button>
        <button type="submit" class="danger" data-delete>删除所选图纸</button>
      </div>
    </form>`;
  const field = (name) => dialog.querySelector(`[data-${name}]`);
  const files = field("files");
  const message = field("result");
  const cancel = field("cancel");
  const remove = field("delete");
  const form = dialog.querySelector("form");
  let pending = false;
  let canRetryUpload = false;
  let entries;

  field("instructions").textContent = hasUpload
    ? `${capacityMessage(issue)} 本次上传 ${formatBytes(pendingSize)}，请勾选要删除的图纸。`
    : "勾选要从 S3 删除的图纸。";
  function checkboxes() {
    return [...files.querySelectorAll("input[type=checkbox]")];
  }

  function checkedJobs() {
    return checkboxes().filter((entry) => entry.checked).map((entry) => entries.get(entry.value));
  }

  function renderSelection() {
    const selected = checkedJobs();
    const size = selected.reduce((sum, job) => sum + (job.sizeBytes ?? 0), 0);
    const total = selected.every((job) => Number.isSafeInteger(job.sizeBytes)) && selected.length
      ? ` · 脚本共 ${formatBytes(size)}` : "";
    field("selected").textContent = `已选 ${selected.length} 张${total}`;
    if (hasUpload) remove.textContent = !selected.length && canRetryUpload ? "重试上传" : "删除所选并重试上传";
    remove.disabled = pending || (!selected.length && !canRetryUpload);
    cancel.disabled = pending;
    for (const checkbox of checkboxes()) checkbox.disabled = pending;
  }

  function setJobs() {
    entries = new Map(getJobs().map((job) => [job.name, job]));
    files.replaceChildren();
    if (!entries.size) files.textContent = "板内没有可清理的图纸。";
    for (const [name, job] of entries) {
      const row = document.createElement("label");
      const checkbox = document.createElement("input");
      const filename = document.createElement("span");
      const size = document.createElement("small");
      checkbox.type = "checkbox";
      checkbox.value = name;
      filename.dataset.i18nIgnore = "";
      filename.textContent = name;
      size.textContent = Number.isSafeInteger(job.sizeBytes) ? formatBytes(job.sizeBytes) : "";
      row.append(checkbox, filename, size);
      files.append(row);
    }
    renderSelection();
  }

  form.onchange = renderSelection;
  form.onsubmit = async (event) => {
    event.preventDefault();
    if (pending || remove.disabled) return;
    const names = checkedJobs().map((job) => job.name);
    pending = true;
    message.textContent = names.length ? "正在删除所选图纸…" : "正在重试上传…";
    renderSelection();
    try {
      await perform(names);
      dialog.close();
    } catch (error) {
      canRetryUpload = hasUpload && !uploadCapacityIssue(error);
      message.textContent = error.message;
      setJobs();
    } finally {
      pending = false;
      renderSelection();
    }
  };
  dialog.oncancel = (event) => { if (pending) event.preventDefault(); };
  cancel.onclick = () => dialog.close();
  dialog.onclose = () => dialog.remove();
  setJobs();
  document.body.append(dialog);
  dialog.showModal();
}
