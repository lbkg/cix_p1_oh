## bpttool 工具功能说明

### 基本用法
```bash
./bpttool -h
usage: bpttool [-h] {version,make_table,make_disk_image,query_partition} ...

optional arguments:
  -h, --help            show this help message and exit

subcommands:
  {version,make_table,make_disk_image,query_partition}
    version             Prints version of bpttool.
    make_table          Lays out partitions and creates partition table.
    make_disk_image     Creates disk image for loaded with partitions.
    query_partition     Looks up informtion about a partition.
```

### 子命令解释：

- **`version`** - 打印 bpttool 的版本信息
- **`make_table`** - 布局分区并创建分区表
- **`make_disk_image`** - 为加载的分区创建磁盘镜像
- **`query_partition`** - 查询分区的相关信息

### 参数说明：
- **`-h, --help`** - 显示帮助信息

这个工具主要用于cix的分区管理，包括创建分区表、生成磁盘镜像和查询分区信息等功能。
















## cix_tool工具概述

这是一个用于与PDC（Power Delivery Controller）设备通信的工具，版本为v.2024.11.20。


```
./cix_tool -h
    v.2024.11.20
    --pdc <options ... >

    options:
        -v, --version                  show the version information
        -h, --help                     show the help information
        -l, --list                     list out the com table
        -c, --cmd                      pdc command
                                       master mcu:
                                           00: get pdc sw version
                                           01: get wifi ip address
                                           02: get ethernet ip address (default)
                                           03: get ethernet MAC address
                                           04: get wifi MAC address
                                           05: get uart baud
                                           19: pdc firmware reset
                                           20: set pdc SSID
                                           21: set pdc wifi password
                                           22: switch ethernet(0) and wifi(1)
                                           23: set uart baud(9600,19200,57600,115200,460800,1500000)
                                           26: enable ethernet DHCP(1:dhcp, 0:static ip <set 27,28,29>)
                                           27: set ethernet static IP address (172.18.64.47)
                                           28: set ethernet static MASK address (255.255.252.0)
                                           29: set ethernet GateWay address (172.18.64.1)
                                       slave mcu:
                                           00: get pdc sw version
                                           05: get uart baud
                                           19: pdc firmware reset
                                           23: set uart baud(9600,19200,57600,115200,460800,1500000)
                                           24: set jtag en IO level
                                           25: set jtag swl IO level
        -p, --param                    pdc command parameter
        -a, --ip <ip address>          the ip address to connect. if absent, it will come from uart
        -u, --uart <uart name>         the serial port name (default is main, slave with --slave)
        -i, --image <the image file>   the image file to flash into device
            --security-8M              the secure flash: 8M (2x2x2x2)
            --security-16M             the secure flash: 16M (2x2x2x2x2x2x2x2)
        -m, --monitor <rails>          monitor the voltage, current, power
                                       rails are enabled(1) or disabled(0) with bits in u96(0x0000001F)
                                           96bits is valid: 0xFFFFFFFFFFFFFFFFFFFFFFFF
        --postcode                     get post code
        --setio <gpio num> <-p level>  set gpio level
                                           64: UART_SEL0
                                           65: UART_SEL1
                                           66: SPI_PRG_EN
                                           67: SPI_PRG_SEL
                                           68: PWR_OFF
                                           69: RTC_CLR
                                           70: EC_RST
                                           71: WARM_RST
                                           72: PWR_BTN
                                           73: PWRGRP
                                           74: JTAG_SW_L
                                           75: SOC_RESET1
                                           76: POWER_BTN1
                                           77: SOC_RESET2
                                           78: POWER_BTN2
                                           79: JTAG_SW_F
        --getio <gpio num>             get gpio level
                                           34: SLP_S5
                                           35: RSMRST
                                           14: APU_RST
                                           21: SLP_S3
                                           22: SYS_PWRGD
                                           include all --setio
        -r, --readspi <offset pos>     read spi flash content from the offset position
        --len <length>                 the lenght of reading the spi flash content(default is 1)
        -o, --output <output file>     the output file
        -s, --string <string>          send a string with '\n' to the uart
        --power-on                     power on for the target device
        --power-off                    power off for the target device
        --power-reset                  power reset for the target device
        --power-wakeup                 power wakeup for the target device
        --switch-uart <uart id>        switch and start uart log for the target device (0:UEFT, 1:SFH, 2:CSU_PM, 3:CSU_SE)
        --enable-update-firmware       enable update the firmware of PDC
        --enable-jtag                  enable pdc jtag
        --disable-jtag                 disable pdc jtag and enable other jtag
        --enable-scan                  enable scan
        --old-pdc                      adapter to the old pdc
        --usb-uart                     use uart instead of ftdi

    examples:
        Get PDC ip address with uart
            pdc -c 02
        Set and startup PDC WIFI
            pdc -c 20 -p Cix-Office
            pdc -c 21 -p Cix@20211015
            pdc -c 22 -p 1
            pdc -c 19 --slave
            pdc -c 19
            pdc -c 24 -p 0
            pdc -c 25 -p 0
        Flash an image file and the ip address is from uart:
            pdc -i yyy/xxx.img
        Flash an image file with the ip address
            pdc -i yyy/xxx.img -a 172.16.64.69
        Monitor the power rails
            pdc -a 172.16.64.69 -m 0x00FFFFFF
        Only for testing:
            output the PDC log, and other pdc commands must add ip address (-a xxx.xxx.xxx.xxx)
            pdc --log
            spi flashing retry count
            pdc -i yyy/xxx.img -a 172.16.64.69 --retry 3
            loop flashing into device
            pdc -i yyy/xxx.img -a 172.16.64.69 --loop
            enable flash pdc device firmware
            pdc --update
            reset pdc device
            pdc --reset
        Check spi flash and the image file
            pdc -i yyy/xxx.img -a 172.16.64.69 --checkspi
        Read spi flash content
            pdc -a 172.16.64.69 -r 0x0 --len 0x600000 -o xxx.bin
```


### 主要功能模块

#### 1. 基础信息查询
- `-v, --version`：显示版本信息
- `-h, --help`：显示帮助信息
- `-l, --list`：列出通信表

#### 2. PDC命令执行
- `-c, --cmd`：执行PDC命令，支持主MCU和从MCU的各种操作：
  - 获取PDC软件版本
  - 获取WiFi和以太网IP地址、MAC地址
- `-p, --param`：PDC命令参数

#### 3. 通信配置
- `-a, --ip`：指定连接IP地址（如不指定则使用串口）
- `-u, --uart`：指定串口名称（默认主串口，从串口需加`--slave`）

#### 4. 固件烧录
- `-i, --image`：烧录镜像文件到设备
- 安全闪存选项：`--security-8M`、`--security-16M`

#### 5. 电源监控
- `-m, --monitor`：监控电压、电流、功率，支持96位配置

#### 5. GPIO控制
- `--setio`：设置GPIO电平
- `--getio`：获取GPIO电平

#### 6. SPI闪存操作
- `-r, --readspi`：从偏移位置读取SPI闪存内容
- `--len`：读取长度（默认为1）
- `-o, --output`：输出文件

#### 7. 电源管理
- `--power-on`：目标设备上电
- `--power-off`：目标设备断电
- `--power-reset`：目标设备电源复位
- `--power-wakeup`：目标设备唤醒

#### 8. 串口切换
- `--switch-uart`：切换并启动目标设备串口日志

### 使用示例

工具提供了多个使用示例，包括：
- 通过串口获取PDC IP地址
- 设置和启动PDC WiFi
- 烧录镜像文件（支持通过IP地址或串口）
- 电源轨监控
- SPI闪存内容读取

这个工具主要用于PDC设备调试、固件烧录和电源管理。









## mk-part-fat工具概述

这是一个用于创建VFAT格式分区镜像文件的工具。



```
 ./mk-part-fat -h
Usage:
    ./mk-part-fat -o OUTPUT -s SIZE [-l VOLUME-NAME] [SOURCE-FILE TARGET-FILE]...
    ./mk-part-fat -h
Create partition image file OUTPUT formatted as vfat.

    -o OUTPUT
       OUTPUT will be created if it doesn't already exist.
       If it already exists it must be a regular file (not a block device) and
       the content will be discarded.
    -s SIZE
       Set the size of the created file OUTPUT to SIZE bytes.
       Special value "AUTO" will make the partition image as small as possible
       (with-in reason).
       The final size of the AUTO sized file-system will be rounded up to the
       nearest 1K.
    -l VOLUME-NAME
       Sets the volume name (label) of the filesystem.
       The VOLUME-NAME can be up to 11 characters long. The default is no label.

The SIZE argument can be given an optional unit (example: 10K is 10*1024).
Units are K,M,G,T,P,E,Z,Y (powers of 1024) or KB,MB,... (powers of 1000).

Each SOURCE-FILE TARGET-FILE pair describe one file read from SOURCE_FILE and
written to OUTPUT as TARGET-FILE.
Directories in TARGET-FILE are created as needed.
```

### 主要参数说明

#### 必需参数
- `-o OUTPUT`：指定输出文件路径
  - 如果文件不存在会自动创建
  - 如果文件已存在，必须是普通文件（不能是块设备），内容将被丢弃

#### 可选参数
- `-s SIZE`：设置输出文件的大小
  - 特殊值`AUTO`会让分区镜像尽可能小（合理范围内）
  - AUTO大小的文件系统最终大小会向上取整到最近的1K
- `-l VOLUME-NAME`：设置文件系统的卷标（标签）
  - 卷标最多11个字符
  - 默认无标签

#### 文件复制功能
- `SOURCE-FILE TARGET-FILE`：源文件到目标文件的映射对
  - 每个对描述一个从源文件读取并写入输出文件作为目标文件的过程
  - 目标文件中的目录会根据需要自动创建

### 大小单位说明

SIZE参数可以指定单位：
- **二进制单位**：K, M, G, T, P, E, Z, Y（1024的幂）
- **十进制单位**：KB, MB, GB, TB, PB, EB, ZB, YB（1000的幂）

### 使用示例

```bash
# 创建指定大小的VFAT分区镜像
./mk-part-fat -o output.img -s 10M

# 使用AUTO大小创建最小分区镜像
./mk-part-fat -o output.img -s AUTO

# 创建带卷标的分区镜像
./mk-part-fat -o output.img -s 10M -l MYVOLUME

# 创建分区镜像并复制文件
./mk-part-fat -o output.img -s 10M file1.txt /path/to/file1.txt

# 显示帮助信息
./mk-part-fat -h
```

这个工具主要用于创建VFAT格式的分区镜像，支持自定义大小、卷标和文件复制功能。


