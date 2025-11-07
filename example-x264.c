#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <unistd.h>
#include <x264.h>

static const char DEVICE[] = "/dev/video0";
static const char OUTPUT_FILE[] = "output.h264";  // Output H264 file

int fd;
struct {
  void *start;
  size_t length;
} *buffers;
unsigned int num_buffers;
struct v4l2_requestbuffers reqbuf = {0};

// x264 encoder variables
x264_t *encoder = NULL;
x264_param_t param;
x264_picture_t pic_in, pic_out;
FILE *h264_file;

// Wrapper around ioctl calls.
static int xioctl(int fd, int request, void *arg) {
    int r;
    do {
        r = ioctl(fd, request, arg);
    } while (-1 == r && EINTR == errno);
    return r;
}

static void init_mmap(void) {
    reqbuf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    reqbuf.memory = V4L2_MEMORY_MMAP;
    reqbuf.count = 5;
    if (-1 == xioctl(fd, VIDIOC_REQBUFS, &reqbuf)) {
        perror("VIDIOC_REQBUFS");
        exit(errno);
    }

    if (reqbuf.count < 2) {
        printf("Not enough buffer memory\n");
        exit(EXIT_FAILURE);
    }

    buffers = calloc(reqbuf.count, sizeof(*buffers));
    assert(buffers != NULL);

    num_buffers = reqbuf.count;
    
    // Create the buffer memory maps
    struct v4l2_buffer buffer;
    for (unsigned int i = 0; i < reqbuf.count; i++) {
        memset(&buffer, 0, sizeof(buffer));
        buffer.type = reqbuf.type;
        buffer.memory = V4L2_MEMORY_MMAP;
        buffer.index = i;

        // Note: VIDIOC_QUERYBUF, not VIDIOC_QBUF, is used here!
        if (-1 == xioctl(fd, VIDIOC_QUERYBUF, &buffer)) {
            perror("VIDIOC_QUERYBUF");
            exit(errno);
        }

        buffers[i].length = buffer.length;
        buffers[i].start = mmap(
            NULL,
            buffer.length,
            PROT_READ | PROT_WRITE,
            MAP_SHARED,
            fd,
            buffer.m.offset
        );

        if (MAP_FAILED == buffers[i].start) {
            perror("mmap");
            exit(errno);
        }
    }
}

static void init_device() {
    struct v4l2_fmtdesc fmtdesc = {0};
    fmtdesc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    // Get the format with the largest index and use it
    while(0 == xioctl(fd, VIDIOC_ENUM_FMT, &fmtdesc)) {
        fmtdesc.index++;
    }
    printf("\nUsing format: %s\n", fmtdesc.description);
    
    struct v4l2_format fmt = {0};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    fmt.fmt.pix.width = 640;
    fmt.fmt.pix.height = 480;
    fmt.fmt.pix.pixelformat = fmtdesc.pixelformat;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;

    if (-1 == xioctl(fd, VIDIOC_S_FMT, &fmt)) {
        perror("VIDIOC_S_FMT");
        exit(errno);
    }

    char format_code[5];
    strncpy(format_code, (char*)&fmt.fmt.pix.pixelformat, 5);
    printf(
        "Set format:\n"
        " Width: %d\n"
        " Height: %d\n"
        " Pixel format: %s\n"
        " Field: %d\n\n",
        fmt.fmt.pix.width,
        fmt.fmt.pix.height,
        format_code,
        fmt.fmt.pix.field
    );

    init_mmap();
}

static void init_x264_encoder() {
    x264_param_default_preset(&param, "fast", "zerolatency");

    param.i_width = 640;     // Video width
    param.i_height = 480;    // Video height
    param.i_fps_num = 30;    // Frame rate (30 fps)
    param.i_fps_den = 1;

    // Set pixel format to I420 (YUV420p)
    param.i_csp = X264_CSP_I420;
    param.b_vfr_input = 0;

    if (x264_param_apply_profile(&param, "high") < 0) {
        printf("Failed to apply x264 profile\n");
        exit(EXIT_FAILURE);
    }

    encoder = x264_encoder_open(&param);

    if (!encoder) {
        printf("Failed to open x264 encoder\n");
        exit(EXIT_FAILURE);
    }

    // Initialize the picture
    x264_picture_alloc(&pic_in, X264_CSP_I420, 640, 480);

    // Open the output file to store the encoded H.264 data
    h264_file = fopen(OUTPUT_FILE, "wb");
    if (!h264_file) {
        perror("Failed to open output file");
        exit(EXIT_FAILURE);
    }
}

static void encode_frame(const void *pBuffer) {
    // Copy the captured frame to the x264 input picture
    // For simplicity, assuming the input is YUV420 (you may need to convert formats)
    memcpy(pic_in.img.plane[0], pBuffer, 640 * 480);             // Y plane
    memcpy(pic_in.img.plane[1], pBuffer + 640 * 480, 320 * 240); // U plane
    memcpy(pic_in.img.plane[2], pBuffer + 640 * 480 + 320 * 240, 320 * 240); // V plane

    // Encode the frame
    int i_nal;
    x264_nal_t *nal;
    int ret = x264_encoder_encode(encoder, &nal, &i_nal, &pic_in, &pic_out);
    if (ret < 0) {
        printf("Error encoding frame\n");
        exit(EXIT_FAILURE);
    }

    // Write the encoded data to the file
    for (int i = 0; i < i_nal; i++) {
        fwrite(nal[i].p_payload, 1, nal[i].i_payload, h264_file);
    }
}

static void start_capturing(void) {
    enum v4l2_buf_type type;

    struct v4l2_buffer buffer;
    for (unsigned int i = 0; i < num_buffers; i++) {
        memset(&buffer, 0, sizeof(buffer));
        buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buffer.memory = V4L2_MEMORY_MMAP;
        buffer.index = i;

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

static void stop_capturing(void) {
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    if (-1 == xioctl(fd, VIDIOC_STREAMOFF, &type)) {
        perror("VIDIOC_STREAMOFF");
        exit(errno);
    }
}

static int read_frame(void) {
    struct v4l2_buffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buffer.memory = V4L2_MEMORY_MMAP;

    if (-1 == xioctl(fd, VIDIOC_DQBUF, &buffer)) {
        switch(errno) {
            case EAGAIN:
                return 0;
            case EIO:
            default:
                perror("VIDIOC_DQBUF");
                exit(errno);
        }
    }

    assert(buffer.index < num_buffers);

    encode_frame(buffers[buffer.index].start);

    if (-1 == xioctl(fd, VIDIOC_QBUF, &buffer)) {
        perror("VIDIOC_QBUF");
        exit(errno);
    }

    return 1;
}

static void main_loop(void) {
    unsigned int count = 100; // Record 100 frames
    while(count-- > 0) {
        fd_set fds;
        struct timeval tv;
        int r;

        for (;;) {
            FD_ZERO(&fds);
            FD_SET(fd, &fds);

            tv.tv_sec = 2;
            tv.tv_usec = 0;

            r = select(fd + 1, &fds, NULL, NULL, &tv);

            if (-1 == r) {
                if (EINTR == errno) continue;
                perror("select");
                exit(errno);
            }

            if (0 == r) {
                fprintf(stderr, "select timeout\n");
                exit(EXIT_FAILURE);
            }

            if (read_frame()) break;
        }
    }
}

int main(void) {
    fd = open(DEVICE, O_RDWR);
    if (fd < 0) {
        perror(DEVICE);
        return errno;
    }

    init_device();
    init_x264_encoder();
    start_capturing();
    main_loop();
    stop_capturing();

    // Cleanup
    x264_encoder_close(encoder);
    fclose(h264_file);
    for (unsigned int i = 0; i < reqbuf.count; i++)
        munmap(buffers[i].start, buffers[i].length);
    free(buffers);
    close(fd);

    printf("\nDone.\n");
    return 0;
}
