const { spawn } = require("node:child_process");
const fs = require("node:fs/promises");
const os = require("node:os");
const path = require("node:path");

const PUBLIC_ORIGIN_PATTERN =
  /https:\/\/[a-z0-9](?:[a-z0-9-]*[a-z0-9])?\.trycloudflare\.com\/?/i;

class PublicTunnel {
  constructor({ executable, localOrigin, timeoutMs = 35000 }) {
    this.executable = executable;
    this.localOrigin = localOrigin;
    this.timeoutMs = timeoutMs;
    this.process = null;
    this.origin = "";
    this.configPath = "";
    this.temporaryDirectory = "";
    this.outputBuffer = "";
    this.closed = false;
  }

  async start() {
    await fs.access(this.executable).catch(() => {
      throw new Error(
        "公网隧道组件缺失，请重新安装或重新解压完整应用。",
      );
    });
    this.temporaryDirectory = await fs.mkdtemp(
      path.join(os.tmpdir(), "yijing-cloudflared-"),
    );
    this.configPath = path.join(this.temporaryDirectory, "config.yml");
    await fs.writeFile(this.configPath, "metrics: 127.0.0.1:0\n", "utf8");

    return new Promise((resolve, reject) => {
      let settled = false;
      let registered = false;
      let origin = "";
      let lastOutput = "";
      const timer = setTimeout(() => {
        if (!settled) {
          settled = true;
          this.close().catch(() => {});
          reject(
            new Error(
              lastOutput ||
                "无法连接 Cloudflare 隧道，请检查网络后重试。",
            ),
          );
        }
      }, this.timeoutMs);

      const finish = (error) => {
        if (settled) {
          return;
        }
        settled = true;
        clearTimeout(timer);
        if (error) {
          const message = String(error?.message || error);
          reject(
            /429|Tunnelstore request failed/i.test(message)
              ? new Error(
                  "Cloudflare 公网隧道请求过于频繁，请稍后重试。",
                )
              : error,
          );
        } else {
          this.origin = origin;
          resolve({ origin });
        }
      };

      try {
        this.process = spawn(
          this.executable,
          [
            "tunnel",
            "--config",
            this.configPath,
            "--no-autoupdate",
            "--loglevel",
            "info",
            "--output",
            "json",
            "--protocol",
            "auto",
            "--max-edge-addr-retries",
            "0",
            "--url",
            this.localOrigin,
          ],
          {
            windowsHide: true,
            stdio: ["ignore", "pipe", "pipe"],
          },
        );
      } catch (error) {
        finish(new Error(`无法启动 Cloudflare 隧道：${error.message}`));
        return;
      }

      const consume = (chunk) => {
        this.outputBuffer += chunk.toString();
        let newline = this.outputBuffer.indexOf("\n");
        while (newline >= 0) {
          const line = this.outputBuffer.slice(0, newline).replace(/\r$/, "");
          this.outputBuffer = this.outputBuffer.slice(newline + 1);
          this.handleLine(line, (message) => {
            const found = message.match(PUBLIC_ORIGIN_PATTERN);
            if (found) {
              origin = found[0].replace(/\/$/, "");
            }
            if (/Registered tunnel connection/i.test(message)) {
              registered = true;
            }
            lastOutput = message.slice(0, 220);
            if (origin && registered) {
              setTimeout(() => finish(), 1200);
            }
          });
          newline = this.outputBuffer.indexOf("\n");
        }
      };

      this.process.stdout.on("data", consume);
      this.process.stderr.on("data", consume);
      this.process.on("error", (error) => {
        finish(new Error(`Cloudflare 隧道启动失败：${error.message}`));
      });
      this.process.on("exit", (code) => {
        if (!settled) {
          finish(
            new Error(
              lastOutput ||
                `Cloudflare 隧道提前退出，代码 ${code ?? "未知"}。`,
            ),
          );
        }
        this.process = null;
      });
    });
  }

  handleLine(line, onMessage) {
    let message = line;
    try {
      const parsed = JSON.parse(line);
      message =
        typeof parsed.message === "string" ? parsed.message : JSON.stringify(parsed);
    } catch {
      // cloudflared occasionally writes plain human-readable diagnostics.
    }
    if (message) {
      onMessage(message);
    }
  }

  async close() {
    if (this.closed) {
      return;
    }
    this.closed = true;
    if (this.process && !this.process.killed) {
      this.process.kill();
      await new Promise((resolve) => {
        const timer = setTimeout(resolve, 4000);
        this.process?.once("exit", () => {
          clearTimeout(timer);
          resolve();
        });
      });
    }
    this.process = null;
    await fs.rm(this.temporaryDirectory, {
      recursive: true,
      force: true,
    }).catch(() => {});
  }
}

module.exports = { PublicTunnel };
