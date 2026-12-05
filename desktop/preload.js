const { contextBridge, ipcRenderer } = require("electron");

contextBridge.exposeInMainWorld("chessAPI", {
  getState: (moves) => ipcRenderer.invoke("chess:state", moves),
  createOnlineRoom: () => ipcRenderer.invoke("online:create"),
  joinOnlineRoom: (url) => ipcRenderer.invoke("online:join", url),
  makeOnlineMove: (move) => ipcRenderer.invoke("online:move", move),
  resignOnlineGame: () => ipcRenderer.invoke("online:resign"),
  restartOnlineGame: () => ipcRenderer.invoke("online:restart"),
  leaveOnlineRoom: () => ipcRenderer.invoke("online:leave"),
  copyText: (text) => ipcRenderer.invoke("app:copy", text),
  onOnlineEvent: (callback) => {
    const listener = (_event, payload) => callback(payload);
    ipcRenderer.on("online:event", listener);
    return () => ipcRenderer.removeListener("online:event", listener);
  },
  close: () => ipcRenderer.invoke("app:close"),
});
