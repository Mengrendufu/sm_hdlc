# sm_hdlc

## 帧格式

`0x7E | Seq | RecID | Length(0..255) | Payload | Checksum | 0x7E`

`Checksum`：累加和（单字节）

## 默认转义

转义范围：Seq ~ Checksum

转义符：0x7D, 0x7E

转义运算：0x20 ^ byte_

## 编码器运行上下文

### 宿主所有

宿主显式锚定编码器的谓语mounting，无需传递上下文。

One-Shot 式 dispatch，典型场景：DMA整帧式编码。

### 独立运行上下文

每实例一套谓语：帧emit谓语、帧gc谓语（按需）、帧结束通知谓语，各自从静态存储取自己的状态，谓语不带上下文参数。

典型场景：纯编码器ISR泵。

## 解码器运行上下文

通常运行在其独立上下文，须在构造阶段锚定完整验证帧的处理callback和帧内存的acquire谓语。

## License

WTFPL v2，见 [LICENSE](LICENSE)。
