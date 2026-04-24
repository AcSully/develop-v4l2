# 示例 5

从视频流中采集帧。

## 概述

本示例演示了以下 ioctl 的使用：

1. [`VIDIOC_STREAMON`](https://www.linuxtv.org/downloads/v4l-dvb-apis-new/uapi/v4l/vidioc-streamon.html?highlight=vidioc_streamon)
2. [`VIDIOC_STREAMOFF`](https://www.linuxtv.org/downloads/v4l-dvb-apis-new/uapi/v4l/vidioc-streamon.html?highlight=vidioc_streamon)
3. [`VIDIOC_QBUF`](https://www.linuxtv.org/downloads/v4l-dvb-apis-new/uapi/v4l/vidioc-qbuf.html)
4. [`VIDIOC_DQBUF`](https://www.linuxtv.org/downloads/v4l-dvb-apis-new/uapi/v4l/vidioc-qbuf.html)

这些 ioctl 用于启用/禁用视频流以及处理缓冲区的入队/出队操作。

## 输出示例

```
$ ./example-5

Using format: Motion-JPEG
Set format:
 Width: 640
 Height: 480
 Pixel format: MJPG
 Field: 1

....................................................................................................

Done.
```

## 代码解析

本示例结合了前面示例中的所有内容，并添加了视频流 ioctl 以从设备实际捕获视频数据。

首先，在 `init_device()` 方法中初始化设备和缓冲区。此方法很大程度上复制了前面示例中演示的设置。随后调用 `start_capturing()` 方法：

```
static void start_capturing(void) {
  enum v4l2_buf_type type;

  struct v4l2_buffer buffer;
  for (unsigned int i = 0; i < num_buffers; i++) {
    /* 注意我们设置 bytesused = 0，这将使其等于缓冲区长度
     * 参见
     * - https://www.linuxtv.org/downloads/v4l-dvb-apis-new/uapi/v4l/vidioc-qbuf.html?highlight=vidioc_qbuf#description
     * - https://www.linuxtv.org/downloads/v4l-dvb-apis-new/uapi/v4l/buffer.html#c.v4l2_buffer
     */
    memset(&buffer, 0, sizeof(buffer));
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buffer.memory = V4L2_MEMORY_MMAP;
    buffer.index = i;

    // 使用 VIDIOC_QBUF 将缓冲区入队
    if (-1 == xioctl(fd, VIDIOC_QBUF, &buffer)) {
      perror("VIDIOC_QBUF");
      exit(errno);
    }
  }

  type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

  if (-1 == xioctl(fd, VIDIOC_STREAMON, &type)) {
    perror("VIDIOC_STREAMON");
    exit(errno);
  }
  
}
```

首先，每个缓冲区通过调用 `VIDIOC_QBUF` 入队。随后，通过调用 `VIDIOC_STREAMON` 方法启用数据流。

`main()` 方法随后进入 `mainloop()` 函数调用。此方法主要使用 Linux 系统调用来探测设备，以确定设备何时准备好进行读取。当设备准备好时，将调用 `read_frame()` 方法。如果 `read_frame()` 返回 1，则退出无限 for 循环，并将帧计数减一。

```
static int read_frame(void) {
  struct v4l2_buffer buffer;
  memset(&buffer, 0, sizeof(buffer));
  buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  buffer.memory = V4L2_MEMORY_MMAP;

  // 出队一个缓冲区
  if (-1 == xioctl(fd, VIDIOC_DQBUF, &buffer)) {
    switch(errno) {
    case EAGAIN:
      // 出队队列中没有缓冲区
      return 0;
    case EIO:
      // 继续执行
    default:
      perror("VIDIOC_DQBUF");
      exit(errno);
    }
  }

  assert(buffer.index < num_buffers);

  process_image(buffers[buffer.index].start);

  // 将缓冲区重新入队
  if (-1 == xioctl(fd, VIDIOC_QBUF, &buffer)) {
    perror("VIDIOC_QBUF");
    exit(errno);
  }

  return 1;
}
```

`read_frame()` 方法首先使用 `VIDIOC_DQBUF` ioctl 从出队队列中取出一个缓冲区。然后，出队缓冲区中的数据被传递给 `process_image()` 方法。此方法基本上是一个虚拟方法，每次调用时会在屏幕上写入一个 `.` 字符。最后，缓冲区被放回驱动程序的入队队列中。

捕获完所有帧后，在 `stop_capturing()` 方法中禁用视频流，最后在 `main` 方法结束时清理资源。

```
  // 清理
  for (unsigned int i = 0; i < reqbuf.count; i++)
    munmap(buffers[i].start, buffers[i].length);
  free(buffers);
  close(fd);
```

## STM32MP1 平台适配

本项目已针对 STM32MP1 嵌入式平台进行适配，包含以下特性：

- 使用 ARM 交叉编译工具链 (`arm-none-linux-gnueabihf-gcc`)
- 集成 x264 H.264 编码器静态库
- 支持从摄像头设备 (`/dev/video0`) 采集视频帧
- 可将采集的视频编码为 H.264 格式输出

## 文件说明

- `capture.c` - 来自 linuxtv.org 的经典 V4L2 视频采集示例代码
- `example-5_ori.c` - 纯 V4L2 视频采集示例（无编码功能）
- `example-5.c` - 集成 x264 编码器的视频采集示例
- `example-x264.c` - 另一个版本的 x264 编码实现
- `Makefile` - 构建脚本，配置交叉编译环境
- `libs/x264/` - x264 编码库的头文件和静态库

## 构建与运行

```bash
# 编译项目
make

# 在 STM32MP1 设备上运行
./example-5
```

## 原始来源

本项目基于 linuxtv.org 的 V4L2 API 文档示例，并针对 STM32MP1 平台进行了适配修改。