# 团队协作指南（GitHub Desktop）

本文给同小组同学使用：如何获得修改权限、第一次克隆、每次改代码怎样提交和合并，出问题怎样处理。

## 1. 先让 owner 给你权限

仓库地址：<https://github.com/GaLa322/GaLa_s_git>

仓库目前是 **Public**：任何人都能用浏览器查看、用 GitHub Desktop 克隆；但 **只有 owner（GaLa322）和被邀请的 collaborator 能向这个仓库 push**。

1. owner 打开仓库网页 → **Settings** → **Collaborators and teams**（旧版叫 Collaborators）→ **Add people**。
2. 输入每位组员的 **GitHub 用户名**（不是邮箱显示名），添加并选择 **Write** 权限。
3. 被邀请的同学到 GitHub 通知或邮箱里 **Accept invitation**。
4. 接受后，这个仓库就在 **GitHub Desktop → File → Clone repository → Your repositories** 里能看到了。

> 暂时不想加 collaborator 也可以：同学 **Fork** 仓库 → 在自己副本改 → 发起 Pull Request，由 owner 合并。但同组直接改，推荐邀请为 collaborator。

## 2. 第一次安装和克隆（每人一次）

1. 打开 **GitHub Desktop**，登录自己的 GitHub 账号。
2. **File → Clone repository → URL**，输入：

   ```text
   https://github.com/GaLa322/GaLa_s_git.git
   ```

3. 本地路径建议选纯英文、不带 OneDrive 的目录，例如：

   ```text
   D:\GaLa_s_git
   ```

   不要放在中文路径或云同步目录里，Keil/CubeMX 对路径比较敏感。
4. 点 **Clone**。克隆完 `D:\GaLa_s_git\Topic_C_FM_Monitor\` 就是完整项目：
   - 固件工程：`Topic_C_FM_Monitor\FM_Monitor_P1\MDK-ARM\FM_Monitor_P1.uvprojx`
   - 调试文档：`Topic_C_FM_Monitor\02_开发计划\`
5. 在 GitHub Desktop 选 **Repository → Show in Explorer** 可以直接打开克隆目录。

## 3. 日常开发：每次先同步、开分支、再改

### 3.1 开工前先同步

1. 确认左上角 **Current repository** 是 `GaLa_s_git`。
2. 点 **Fetch origin**。如果显示 **Pull origin**，点它，把别人刚合并的更新拉到本地。
3. 确认 **Current branch** 是 `main`，且 Changes 是空的（没有未提交修改）。

### 3.2 建自己的分支（不要直接在 main 上做大改动）

1. 点 **Current branch → New branch**。
2. 命名建议：`feat/p5-scan`、`fix/tea5767-timeout`、`feat/p4-flash`。一个人一个模块名，不要都用 `my-branch`。
3. 点 **Create branch**。从现在开始你的提交都进这个分支，不会影响别人的 main。

> 你新建的只有本地分支，第一次点 **Publish branch** 后才会上传 GitHub。

### 3.3 改代码并验证

- 用 Keil 打开 `Topic_C_FM_Monitor\FM_Monitor_P1\MDK-ARM\FM_Monitor_P1.uvprojx` 修改、编译、烧录。
- 改完至少确认：
  - Keil **0 Error / 0 Warning**（当前 32 KB 余量只有约 44 B，新增长字符串可能链接失败）；
  - 实际测试过，或明确在提交说明里写“未硬件验证”。
- 回到 GitHub Desktop，点 **Changes**。逐个点文件看 diff，确认没混入无关改动。

### 3.4 提交 commit

1. 在 Changes 左下角填写 **Summary**，例如：

   ```text
   fix(tea5767): 调台等待 60ms 改为 200ms
   ```

2. **Description** 写清：改了什么、为什么、怎么验证/还差什么，例如：

   ```text
   现象：fm 87.5 后读回 98.0，命令慢一拍。
   修改：cli.c 等待 200ms；扫描每点 40ms -> 120ms。
   验证：Keil 0 Error/0 Warning；待重新烧录后实测。
   ```

3. 点 **Commit to <你的分支>**。
4. 点上方 **Push origin**。

### 3.5 发起 Pull Request 并合并

1. Push 后点 GitHub Desktop 的 **Create Pull Request**（或浏览器打开 GitHub 仓库，点 **Compare & pull request**）。
2. base 选 `main`，compare 选你的分支。
3. 标题和说明写“做了什么/怎么测的”；把同学设为 **Reviewer**，让至少一个人看 diff。
4. 同学在 **Files changed** 看代码、留评论；你改完再 push，同一个 PR 会自动更新。
5. 通过后在 PR 页面点 **Merge pull request**（推荐 **Squash and merge**，让 main 历史干净），再点 **Delete branch**。
6. 所有人回到 GitHub Desktop：切到 `main` → **Fetch origin** → **Pull origin**，拿到合并后的结果；再开下一个分支。

## 4. 两个人同时改，怎样不互相覆盖

- **先拉再改**：每天开工前 `Fetch → Pull`；不要一条分支用一周还不合并。
- **小步提交**：一次 PR 只做一件事，尽量不超过几百行；越早合并，冲突越少。
- **提前分工文件**：
  - P4 存储：`w25q80.c/h`、`config_store.c/h`、`log_store.c/h`
  - P5 扫描：`sweep.c/h`
  - P6 网络：`esp01.c/h`、`comm.c/h`（PC 端另建 `pc/`）
  - `cli.c`、`app_config.h`、`FM_Monitor_P1.uvprojx` 是公共文件，改之前先在群里说一声，尽量不要多人同时大改。
- **不提交构建垃圾**：`.gitignore` 已排除 `.uvguix.*`、`Objects/`、`Listings/`、`build_*.log`、`.o/.axf/.map` 等；不要用 `git add -f` 绕过。唯一例外是保留的 `MDK-ARM/FM_Monitor_P1/FM_Monitor_P1.hex`，方便没装 Keil 的同学直接烧录。
- **不提交密码**：WiFi 名/密码、token、个人账号信息不要写进代码；`cfg` 配置只存在板子 Flash。

## 5. 如果你开始改以后，main 又被别人更新了

GitHub Desktop 会提示你的分支落后。两种处理：

1. **推荐：把 main 合进你的分支**
   - 在 GitHub Desktop 切到你的分支（确认当前是你自己的分支）。
   - 选 **Branch → Update from main**；如果没有该菜单，选 **Branch → Merge into current branch… → main**。
   - 没冲突：会生成一个 merge commit，正常 push 即可。
   - 有冲突：GitHub Desktop 会列出红色冲突文件；用 VS Code/记事本打开，删掉 `<<<<<<<`、`=======`、`>>>>>>>` 标记并保留正确代码，保存后回到 Desktop 点 **Continue merge**，重新编译验证，再 push。
2. **简单粗暴**：如果分支刚开始、改动很少，可以把改动先 stash（Stash changes）→ 切 main → Pull → 再新建分支逐步应用。不熟时不要用 **Force push**。

> 冲突不要“整文件选一边”了事；尤其 `cli.c`、`sweep.c`、README 可能与别人合并，先看懂两边意图，再编译+测试。

## 6. 遇到问题怎么问

把下面几样发到群里或发给维护者，比只说“跑不起来”快很多：

1. 你在哪个分支/哪次提交（`git log -1 --oneline` 或 GitHub Desktop History 截图）；
2. 串口/Keil 的**完整报错原文**；
3. 复现步骤（输入了哪条命令、接了哪些模块、供电情况）；
4. 已试过什么，结果怎样。

## 7. 最容易犯的错（避坑清单）

- 自己没被邀请为 collaborator 就点 Push → 会报 403；先让 owner 添加并接受邀请。
- 直接在 `main` 上改大功能 → 别人没法安全合并；改成先建分支。
- 改了以后不 pull 就继续写 → 迟早冲突；每天开工先 Fetch/Pull。
- 把编译生成的 `.uvguix`、`Objects/` 或旧 `.zip` 重复提交 → 仓库变脏；看 `.gitignore`。
- 提交到一半换分支 → 先在 Desktop 的 Changes 里看是否还有未提交文件；有就 commit/stash。
