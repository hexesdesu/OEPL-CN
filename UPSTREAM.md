# 上游同步说明

## 基线

| 项目 | 值 |
|---|---|
| 上游仓库 | https://github.com/OpenEPaperLink/OpenEPaperLink |
| 用于 PR 的 fork | https://github.com/hexesdesu/OpenEPaperLink |
| 上游基线 commit | `ffe29875` |
| 导入的 fork 修复 | `a15dc6cd`（ZBS243 自动刷机修复） |
| 导入的 fork 配置 | `f8ce16d6`（S2_CN 编译环境） |

OEPL-CN 的初始代码是从 fork 的 `HEAD` 导出的干净工作区，不包含 `.git` 历史和本地构建产物。

---

## 为什么拆成两个仓库

1. `hexesdesu/OpenEPaperLink` 保持接近上游，只放少量可回传补丁，方便提 PR。
2. `hexesdesu/OEPL-CN` 是发行版，负责删除无关目录、维护中文文档、发布固件。
3. 如果把大量删除直接做在 fork 的 `master` 上，以后同步上游会产生大量冲突，PR 也会夹带无关改动。

---

## 同步策略

运行：

```bash
bash scripts/sync_upstream.sh ../oepl_fork
```

脚本只覆盖源码白名单，例如：

- `ESP32_AP-Flasher/src/`
- `ESP32_AP-Flasher/include/`
- `ESP32_AP-Flasher/lib/`
- `ESP32_AP-Flasher/lib2/`
- `ESP32_AP-Flasher/wwwroot/`
- `ESP32_AP-Flasher/data/`
- 根目录的 `oepl-*.h` 和 `tag_types.h`
- `Tag_Flasher/`、`resources/README.md`、`binaries/ZBS-AP/`
- `resources/tagtypes/` 只同步白名单 ID，见 `docs/TAG_TYPES.md`

脚本**不会覆盖**：

- `ESP32_AP-Flasher/platformio.ini`（OEPL-CN 精简配置）
- `ESP32_AP-Flasher/s2_no_ota.csv`
- `README.md`、`UPSTREAM.md`
- `docs/`、`firmware/`、`patches/`、`scripts/`

同步后必须执行：

```bash
bash scripts/build_s2_cn.sh
```

确认 `S2_CN` 仍然编译通过。

---

## tagtype 源地址改动

为了让 AP 使用 OEPL-CN 精简后的 tagtype 定义，已修改：

- `ESP32_AP-Flasher/src/tag_db.cpp`：默认 repo 改为 `hexesdesu/OEPL-CN`
- `ESP32_AP-Flasher/src/od_session.cpp`：tagtype 下载分支由 `master` 改为 `main`
- `ESP32_AP-Flasher/wwwroot/main.js`：WebUI 按需下载使用 OEPL-CN / `main`
- `ESP32_AP-Flasher/wwwroot/ota.js`：批量更新 tagtype 使用 OEPL-CN / `main`

这些改动属于下游发行定制，不建议回传上游。

## PR 策略

只有满足以下条件的改动才回传上游：

- 不依赖 `S2_CN` 专属配置。
- 不依赖国内内容卡裁剪。
- 不同时夹带目录删除。
- 能用上游原有环境复现。

当前可回传的提交：

- `a15dc6cd`：修复 AP 端 ZBS243 自动刷机失败。

不建议回传的提交：

- `f8ce16d6`：S2_CN 编译环境属于下游定制。

回传流程：

```bash
git -C ../oepl_fork fetch upstream
git -C ../oepl_fork switch -c fix/zbs-ap-flash upstream/master
git -C ../oepl_fork cherry-pick a15dc6cd
git -C ../oepl_fork push -u origin fix/zbs-ap-flash
```

然后在 GitHub 上从 `fix/zbs-ap-flash` 向上游开 PR。
