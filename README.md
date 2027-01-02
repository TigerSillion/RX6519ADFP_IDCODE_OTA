# RX651 Flash 自编程：为什么改一次片内配置，第一步却要搬代码到 RAM？

[English version](README.en.md) · [应用源码](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.c#L29-L89) · [工程配置](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) · [历史 MAP](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L58-L124)

做电机控制时，我们常常关心 ADC 和 PWM 的周期；做 MCU 在线升级时，还得问一个完全不同的问题：**当 Flash 控制器正在写入自己的芯片，CPU 下一条指令从哪里取？** 这份小工程就是一个很直接的观察窗口。它把 RX651 的 Flash FIT 驱动搬到 RAM，调用两次与 IDCODE 配置相关的自编程例程，在两次操作之间读取硬件寄存器，并经调试通道输出。

但名字里的 OTA 容易让人误解：这里只验证一个片内配置操作的最小路径，**没有传输协议、固件下载、镜像认证、断电恢复或自动 Bank 切换**。它不是完整 OTA 方案，也不是通用的设备解锁工具。

> **实验边界**：工程会写入影响芯片访问权限的非易失配置，并在调试输出中打印配置数据。不要直接下载到量产板、陌生设备或任何保存真实凭据的芯片上。本文只讲执行位置、时钟和验证思路，不公开实际 IDCODE 值或配置写入指令序列。真实授权配置的修改应由设备所有者按适用的 RX651 硬件手册、权限策略和批准流程完成。

![Flash 驱动的运行位置与实验流程](docs/flash-execution-flow-zh.svg)

## 1. 先把现场还原出来：到底用了什么？

与很多只能看到截图的 Demo 不同，这个仓库保留了 CS+ 工程、Smart Configurator 文件、链接器子命令和历史构建报告。我们可以直接对照实际配置，不必凭目录名猜版本。

| 项目 | 从仓库核对的值 | 证据 |
|---|---|---|
| MCU | RX651，R5F56519AxFP；BSP 存储型号码 0x9 | [工程](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.mtpj)、[BSP 内存定义](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_bsp/mcu/rx65n/mcu_info.h#L169-L188) |
| 片上存储 | 此配置下 Code Flash 1 MiB、RAM 256 KiB、Data Flash 0 B | [mcu_info.h](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_bsp/mcu/rx65n/mcu_info.h#L169-L188) |
| IDE / 编译器 | CS+ for CC V8.14.00，CC-RX V3.07.00，DefaultBuild | [历史构建报告](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/QualityReport%28RX6519ADFP_IDCODE_OTA%2CDefaultBuild%29.txt) |
| Smart Configurator | RX Communication 插件 V1.02.28.01；C、无 RTOS | [报告](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/QualityReport%28RX6519ADFP_IDCODE_OTA%2CDefaultBuild%29.txt)、[.scfg](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) |
| FIT 版本 | r_bsp 7.70，r_flash_rx 5.22 | [.scfg](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) |
| 供电 / 调试 | BSP 配置 VCC 3300 mV，历史调试器 RX E2 Lite；工程记录目标供电选项 No | [BSP 配置](src/smc_gen/r_config/r_bsp_config.h)、[工程](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.mtpj) |
| 板级外设 | Pins 页没有配置额外管脚；没有 ADC、PWM、SCI 等应用外设配置 | [Pin.c](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_pincfg/Pin.c#L42-L46)、[.scfg](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) |
| Flash 模式 | Code Flash 启用，Code/Data BGO 都关闭，ROM 内直接运行关闭；Bank Mode 字段为 Linear | [r_flash_rx_config.h](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_config/r_flash_rx_config.h#L30-L86)、[Bank Mode](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_config/r_bsp_config.h#L541-L558) |

没有原理图、实物照片、供电波形和运行输出文件，因此不能据此断言开发板型号、封装实际焊接、现场电源电压或者实测成功率。E2 Lite 的实际接线、连接方式和目标电源要根据板子核对，不能照搬名称。

### 120 MHz 的时钟从哪来？

打开 [BSP 时钟生成头文件](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_config/r_bsp_config.h#L264-L407)，可以看到模板注释里举了 24 MHz 晶振的例子。真正生效的值却是另一组：主振荡器关闭，HOCO 开启且频率索引 0 = 16 MHz，PLL 输入源选择 HOCO，前分频 /1，倍频 ×15。不是 24 MHz ×10。

| 时钟 | 算法 | 配置计算值 |
|---|---:|---:|
| PLL | 16 MHz ÷ 1 × 15 | 240 MHz |
| ICLK、PCLKA | 240 MHz ÷ 2 | 120 MHz |
| PCLKB/C/D、FCLK | 240 MHz ÷ 4 | 60 MHz |
| BCLK | 240 MHz ÷ 2 | 120 MHz |

这些是头文件推导值，不是时钟仪器测量值。FCLK 是 Flash 接口时钟，不等同于 CPU 频率；120 MHz 的 CPU 每周期约 8.33 ns，FCLK 每周期约 16.67 ns，也**不等于写一次配置只需 16.67 ns**。Flash 命令执行还有内部状态机时序，需要手册与实测。

## 2. 不是把几个函数声明成 RAM 就够了

设想 CPU 正在从地址 A 处读指令，此刻同一个 Flash 阵列进入 P/E（Program/Erase）模式。如果该区域不能正常取指，CPU 就无法顺畅执行后面的 Flash 驱动，甚至无法走到退出 P/E 的逻辑。能不能同时读取另一 Bank 是芯片型号和模式相关的能力，不能默认支持。

本工程明确选择 **RAM 中执行**（`FLASH_CFG_CODE_FLASH_RUN_FROM_ROM=0`）。它不是把整个应用复制过去，而是让必要的驱动拥有两份地址：

* PFRAM：Flash 中的初始化装载映像。
* RPFRAM：RAM 中的运行地址。
* `R_FLASH_Open()` 在 Flash 驱动初始化前调用 `R_FlashCodeCopy()`，将必要代码从 ROM 装载地址复制到 RAM 地址。向量表不包含在这次复制中，这也是为什么中断策略不能随便改的原因。

以下取自 **历史** [链接文件](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.clnk) 和 [MAP 段表](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L58-L124)：

![MAP 地址对应关系](docs/map-ram-copy-zh.svg)

| 对象 | 起止地址 | 大小 / 意义 |
|---|---|---|
| PResetPRG | 0xFFF00000–0xFFF00055 | 86 B，启动代码段 |
| PFRAM | 0xFFF03DB3–0xFFF046A2 | 0x8F0 = 2,288 B，Flash 装载映像 |
| RPFRAM | 0x00001EDC–0x000027CB | 0x8F0 = 2,288 B，RAM 运行区 |
| EXCEPTVECT | 0xFFFFFF80–0xFFFFFFFB | 124 B，异常向量区 |
| RESETVECT | 0xFFFFFFFC–0xFFFFFFFF | 4 B，复位向量 |

检查方法不是看变量名有没有 RAM，而是看链接器 `-rom=PFRAM=RPFRAM` 关系、两段尺寸是否一致、目标函数是否真的落在 RPFRAM 地址范围。[MAP 函数列表](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L366-L374) 中的两次配置写入例程都位于该范围内。

例如 0x8F0 的字节数 = 8×256+15×16 = 2,288 B。相对于 256 KiB RAM，它约占 0.87%；这是驱动复制区大小，不是整个工程 RAM 用量。历史 MAP 给出的 RAMDATA SECTION 总额为 0x27C6 = 10,182 B；不等于瞬时运行 RAM 峰值。

## 3. 跟着 main() 走一次，而不是先研究各种 Flash 寄存器

打开 [主函数](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.c#L29-L89)，会发现整个实验很短：

1. 初始化 Flash FIT 并检查 `R_FLASH_Open()` 返回值；若失败则落入无限循环。
2. 屏蔽可屏蔽中断，调用第一段用户追加的配置操作；函数返回后恢复中断。
3. `read_and_print_ID()` 从 OSIS 的 16 个字节字段采集数据，写到 RAM 数组，再输出一行。
4. 以同样的结构调用第二段配置恢复实验，再读取和输出。
5. 留在最后的循环里，不继续处理升级任务。

为什么不能把 printf 塞进 P/E 阶段？因为它会引入库函数调用、数据访问、调试输出等依赖，而这些依赖未必都在 RAM 中；同理，中断向量表和 ISR 也没有因为复制了 2,288 B 就自动进入 RAM。本例通过屏蔽中断，把寄存器读取和输出放在操作结束后，简化了实验路径；这仍然不能替代对不可屏蔽异常、调用链和内存位置的完整审查。

[Flash Type 4 源码](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_flash_rx/src/flash_type_4/r_flash_type4.c#L453-L554) 在原 FIT 驱动之后有两个 2025-10-24 标注的用户追加函数，分别执行两次配置操作。两者的基本路径是：进入 P/E → 发起配置操作 → 阻塞等待 Flash Ready（FRDY）→ 退出 P/E。等待循环有计数上限和停止分支；每次 Flash 操作的确切成功条件还需要结合控制器错误状态。**不要把 FRDY=1 理解成写入一定正确**，它说明控制器不再忙，并不能单独证明目标内容正确、复位后的安全状态正确或断电后可恢复。

## 4. 为什么你在串口助手里可能什么都看不到？

应用用的是 `printf`，不是经过 SCI UART 配置的物理串口。BSP 的 `BSP_CFG_USER_CHARPUT_ENABLED=0`，默认 [charput](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/src/smc_gen/r_bsp/mcu/all/lowlvl.c#L64-L87) 等待调试传输缓冲区，再写向 E1/E2 Lite 调试输出接口。仓库没有配置 TX/RX 管脚。

因此，历史工程应理解为**调试器输出路径**。串口助手没有信息不代表 Flash 写失败；也不要把 Console 有信息直接当作硬件状态已经经过复位验证。

| 看到的现象 | 应区分的问题 |
|---|---|
| 主函数第一次进入无限循环 | Flash 驱动初始化结果；不可认为后续操作执行过 |
| Console 没有两行信息 | 是否连接调试器、输出缓冲是否有消费者、程序是否停滞 |
| Console 有两行 | 仅表示程序走到读取/输出路径；必须有返回码与独立状态证据 |
| MAP 出现 0x8F0 两段 | 只能确认历史链接位置；不能证明当前源码重新构建成功 |
| 复位后访问状态与预期不同 | 核对设备所有者授权配置、复位后状态和官方手册，不在量产设备上尝试写入 |

## 5. 把实验从“能打印”变成“可以评审”

仓库里有两个很好的技术线索，也有几个需要明确的边界：

* 两次配置操作的返回值没有被主函数接收；不能把打印动作本身视为成功。生产设计要记录状态而不是输出真实配置内容。
* `setpsw_i()` 是恢复开中断的动作，不是保存并恢复原先 PSW 状态的通用封装；嵌入其他实时程序时应重新审查中断策略。
* 阻塞循环可能占用 CPU，实际耗时没有计时数据，也不是 BGO 方案。若使用 BGO，需重新考虑可重定位向量表、ISR 和回调执行位置、并发访问、失败状态机。
* 历史 MAP 的 `main`、`read_and_print_ID` 在普通程序段中，两个追加函数在 RAM 驱动区；还要检查所有下级调用以及可能的常量和字面量访问。
* 主函数的局部计数 `i` 未初始化就自增，也没有可观察用途；它不是可靠的运行计时器。在安全评审中应按 C 语义检查此处。
* `BSP_CFG_CODE_FLASH_BANK_MODE=1` 是 Linear 模式配置；这个 Demo 没有展示可切换 dual-bank 的完整应用升级方案。
* 实际 IDCODE 语义、适用芯片的安全限制和授权恢复流程应由官方硬件手册确定；本实验不是通用安全策略。

### 安全的静态复查路线

在没有专用测试芯片和授权的前提下，不必运行任何修改安全配置的操作。这些检查可以先做：

1. 只读打开 [CS+ 工程](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.mtpj)，确认当前目标器件；不要自动执行下载或目标写入。
2. 阅读 [Smart Configurator 配置](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/RX6519ADFP_IDCODE_OTA.scfg) 和修改过的 FIT 文件；对照版本一致性，避免重新生成时覆盖用户追加代码。
3. 在独立工作区进行离线编译（本 README 未实际重编）。更新 MAP 后比较 PFRAM/RPFRAM 执行区、符号、向量表和内存配置。
4. 要进行授权的设备实验，先由设备所有者确认设备可恢复、无生产凭据、供电稳定及正式操作规程。记录状态码、独立复位前后状态和可审计结果；任何敏感值不要放进日志或 Git。
5. 真正的 OTA 还需单独设计可信镜像验证、失败回退、断电恢复、固件写入范围和安全配置的生命周期。不能把本例当成现成 OTA 框架。

## 6. 历史证据：这不是今天重新跑过的板子

[QualityReport](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/QualityReport%28RX6519ADFP_IDCODE_OTA%2CDefaultBuild%29.txt) 中记录了 2025-11-04 19:28:55 的构建结果：Error 0、Warning 0，CS+ V8.14.00 / CC-RX V3.07.00。历史 [MAP](https://github.com/TigerSillion/RX6519ADFP_IDCODE_OTA/blob/932623dfda3f88d94306dee5b46b0c2308f4864c/DefaultBuild/RX6519ADFP_IDCODE_OTA.map#L58-L124) 的链接时间为 2025-11-04 09:16:11，两者时间不同；不能默认是同一次完整重编译。[DefaultBuild](DefaultBuild/) 同时保留了 .abs、.mot、.clnk、.map 等生成产物。

本项目说明基于提交 `932623dfda3f88d94306dee5b46b0c2308f4864c` 的源码、链接记录和历史配置。**本次仅改文档，未重新编译或下载，未采集任何 Flash 时序、复位或硬件运行结果。** 参考仓库中的 Renesas [Flash FIT 应用笔记 Rev.5.22](src/smc_gen/r_flash_rx/doc/en/r01an2184ej0522-rx-flash.pdf)；原始固件、生成驱动及版权信息保持原样。

