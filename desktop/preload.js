const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("chessAPI", {
  getState: (moves) => ipcRenderer.invoke("chess:state", moves),
  close: () => ipcRenderer.invoke("app:close"),
});
