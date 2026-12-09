import { contextBridge, ipcRenderer } from "electron";

const windowApi = {
  platform: process.platform,
  setS3Language: async (language: string): Promise<void> => {
    await ipcRenderer.invoke("friend-maker-window:set-s3-language", language);
  },
  minimize: async (): Promise<void> => {
    await ipcRenderer.invoke("friend-maker-window:minimize");
  },
  toggleMaximize: async (): Promise<boolean> => {
    return Boolean(await ipcRenderer.invoke("friend-maker-window:toggle-maximize"));
  },
  close: async (): Promise<void> => {
    await ipcRenderer.invoke("friend-maker-window:close");
  },
};

contextBridge.exposeInMainWorld("friendMakerWindow", windowApi);
