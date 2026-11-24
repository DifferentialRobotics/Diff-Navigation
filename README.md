# Diff-Navigation v1.5.0

## 概述
**Diff-Navigation** 是为**微分智飞**公司旗下教育无人机子品牌**非凸空间**适配的导航避障算法。其基于开源算法 **[EGO-Planner-v2](https://github.com/ZJU-FAST-Lab/EGO-Planner-v2)** ，并由原班人马深度参与算法优化。在继承 **EGO-Planner** 优秀框架的基础上，针对教育无人机平台的特殊需求进行了全面适配和增强，旨在提供更稳定、更可靠的科研体验。

## 实机运行步骤

### 1.拉取代码
  ```
  git clone --recursive -b v1.5.0 https://gitee.com/DifferentialRobotics/Diff-Navigation.git
  ```
 
### 2.安装 Livox-SDK2 并编译开源代码

1. 首次使用，或需要支持 Mid-360s 时，先安装随代码提供的新版 SDK（已安装会自动跳过，可重复执行）：
    ```
    cd ~/Diff-Navigation
    ./sh_files/install_livox_sdk2.sh
    ```

2. 编译开源代码：
    ```
    cd ~/Diff-Navigation/open
    catkin_make
    ```

### 雷达型号说明（Mid-360 / Mid-360s）

程序按以下优先级自动选择雷达驱动：

1. **人工开关（最高）**：
   编辑 `open/src/faster-lio/faster-lio/launch/mapping_mid360.launch`，
   把 `manual_override` 改为 `true`，并按需设置 `lidar_model`：
    ```xml
    <arg name="manual_override" default="true"/>
    <arg name="lidar_model" default="mid360s"/>  <!-- mid360 / mid360s -->
    ```
2. **`/etc/device_sn.xml` 的 `<encrypted_sn>` 第 5-8 位**（从左往右数）：
   - `AB04`：直接使用 Mid-360s，忽略 `<sku>`；
   - `AB03`：读取 `<sku>`，按 `(sku - 1)` 的 Bit2（mask `0b100`）判断：
     Bit2=1（如 sku=5-8、13-16）→ Mid-360s，Bit2=0（如 sku=1-4、9-12）→ Mid-360；
   - 其它值、`encrypted_sn` 缺失或不足 8 位：默认 Mid-360，不再参考 `<sku>`。
3. **文件缺失或解析失败**：默认 Mid-360。

- 启动脚本会自动打印 `[信息] 雷达型号: ...`（含判断来源），可在终端确认当前使用的型号。
- 直接执行 `roslaunch faster_lio mapping_mid360.launch` 不会自动识别，默认 Mid-360；请使用 `sh_files/` 下的启动脚本。

### 3.配置雷达外参

1. 将仓库内的 `config/parameter.yaml` 复制到无人机 NX 主目录，并按实际安装情况填写外参：
    ```
    cp ~/Diff-Navigation/config/parameter.yaml ~/parameter.yaml
    ```
   程序启动时会优先读取 `~/parameter.yaml` 中的 `extrinsic_T`、`extrinsic_R`、`imu_body_T`、`imu_body_R`。
   如果该文件不存在（或其中某项缺失），则使用
   `open/src/faster-lio/faster-lio/config/mid360.yaml` 中的对应默认值。
2. 启动雷达定位脚本测试定位是否正常：
    ```
    cd ~/Diff-Navigation
    ./sh_files/run_lio.sh
    ```
3. 启动脚本后拿起无人机在空中晃动，并沿飞行场地行走一圈后放回原地，查看定位是否稳定。

### 机型配置说明（非凸-α Pro / 非凸-C5）

程序读取 `/etc/device_sn.xml` 中 `<encrypted_sn>` 从左往右第 5-8 位来选择机型配置：

- `AB03`：非凸-α Pro，使用 `config/J30v2.yaml`；
- `AB04`：非凸-C5，使用 `config/C5v3.yaml`；
- 文件缺失、`encrypted_sn` 不足 8 位或前缀无法识别：默认使用非凸-α Pro（`config/J30v2.yaml`）。

`config/J30v2.yaml` 与 `config/C5v3.yaml` 中包含：

- `planner.map_resolution` / `planner.inflation_size`（开源 planner 地图参数）；
- `gain.Kp0-2` / `gain.Kv0-2`（px4ctrl 位置/速度增益）；
- `lio.blind`（faster-lio 点云盲区半径：非凸-α Pro 为 0.4 m，非凸-C5 为 0.2 m），启动脚本会基于 `mid360.yaml` 生成机型专用临时配置并通过 `config_file` 参数传给 faster-lio；直接执行 `roslaunch faster_lio mapping_mid360.launch` 时使用 `mid360.yaml` 默认值 0.4（非凸-α Pro）。

启动脚本会自动打印 `[信息] 机型: ...`（含判断来源和配置文件路径），可在终端确认当前机型。

### 4. 雷达定位自主避障飞行


1. 在启动程序之前，请务必核对关键参数。相关配置项位于`~/Diff-Navigation/config/navigation_config.yaml`文件中。
   
2. 打开遥控器，确认拨杆位置是否正确。

3. 进入 Diff-Navigation 目录并启动开源版或者闭源版雷达定位导航脚本
    ```
    cd ~/Diff-Navigation

    # 启动雷达定位导航脚本(开源版)
    ./sh_files/navigation_open.sh 

    # 启动雷达定位导航脚本(闭源版)
    ./sh_files/navigation_closed.sh

    # 启动车/狗协同脚本 (需要 swarm_bridge、Localization_ws、yolo_ws 工作空间)
    ./sh_files/run_all_with_car.sh

    ```
    > 注意：若没有执行规划任务需求只是测试程序，请保持无人机处于急停状态，以免误触遥控器导致无人机自动起飞！！！

4. 等待约 50 秒，程序完全启动后将自动打开 monitor 用户交互界面，并同时启动 RViz 可视化窗口。


5. 起飞：
    ```
    cd ~/Diff-Navigation
    ./sh_files/takeoff.sh
    ```

6. 执行规划任务：
    ```
    cd ~/Diff-Navigation
    ./sh_files/pub_trigger.sh
    ```

7. 降落：
    ```
    cd ~/Diff-Navigation
    ./sh_files/land.sh
    ```
    > 注意：待无人机落地后及时锁桨并在任务终端输入 ctrl+c 结束任务。
    > 起飞/执行规划任务/返程规划/降落也可使用遥控器控制，详见配套产品手册。


## 致谢与声明
本项目在开发过程中参考并使用了以下开源项目：
- **[EGO-Planner-v2](https://github.com/ZJU-FAST-Lab/EGO-Planner-v2)**，特此感谢浙江大学 **FAST-Lab** 团队的开源贡献。
- **[Faster-LIO](https://github.com/gaoxiang12/faster-lio)** ，特此感谢项目作者团队的开源贡献。
- **[livox_ros_driver2](https://github.com/Livox-SDK/livox_ros_driver2)** 驱动，特此感谢项目作者团队的开源贡献。
- **[VINS-Fusion-gpu](https://github.com/pjrambo/VINS-Fusion-gpu)**，特此感谢项目作者团队的开源贡献。
- **[realsense-ros](https://github.com/realsenseai/realsense-ros)** 驱动，特此感谢项目作者团队的开源贡献。

相关代码均严格遵循原项目的开源许可协议使用，用户在使用本项目时，请务必遵守相应的许可证条款。

# Q&A
**Q: 启动时提示 “Livox-SDK2 版本过旧，不支持 Mid-360s” 怎么办？**

A: 执行以下命令安装随代码提供的新版 SDK，然后重新启动：
```
cd ~/Diff-Navigation
./sh_files/install_livox_sdk2.sh
```
如果刚更新过代码，安装完 SDK 后还需要重新编译：
```
cd ~/Diff-Navigation/open
catkin_make
```

**Q: 启动时提示 “环境变量 LIDAR_IP 未设置” 怎么办？**

A: 在 `~/.zshrc` 中添加雷达实际 IP，然后重新打开终端：
```
export LIDAR_IP=<雷达实际IP>
```

请随时提交问题或讨论，我们会在看到问题后尽快回复。
