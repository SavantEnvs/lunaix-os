// Fuzzes the terminal line discipline (hal/term/lcntls + term_io.c): bytes arriving from a serial
// port / keyboard go through term_notify_data_avaliable() -> lcntl_transform_inseq() (POSIX
// input processing, echo, ERASE/KILL/INTR..., ANSI caret notation) and, when OPOST is set, the
// output transform in term_flush().
//
// Input layout: iflags(2) oflags(2) lflags(2) cc[_NCCS](11), then the received bytes. The header is
// the termios state the port would be in; the line buffers are fixed 64-byte rings reset per input.
#include <hal/term.h>
#include <lunaix/clock.h>
#include "libc_min.h"

#define HALF 64

static char in_a[HALF], in_b[HALF], out_a[HALF], out_b[HALF], scratch[HALF];
static struct rbuffer rb_in_a, rb_in_b, rb_out_a, rb_out_b;

static const uint8_t* feed;
static size_t feed_left;

// the character device behind the terminal: read_async hands over what the port received
static int
dev_read_async(struct device* d, void* buf, off_t off, size_t len)
{
    size_t n = feed_left < len ? feed_left : len;
    memcpy(buf, feed, n);
    feed += n;
    feed_left -= n;
    return (int)n;
}

static int
dev_write(struct device* d, void* buf, off_t off, size_t len)
{
    return (int)len;
}

void
term_sendsig(struct term* tdev, int signal)
{
}

void pwake_all(waitq_t* q) {}
void pwait(waitq_t* q) {}
time_t clock_systime(void) { return 0; }
void yield_current(void) {}

int
LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // 17 header bytes carry the terminal's termios state
    if (size < 17) return -1;

    static struct device chdev;
    static struct term term;
    static struct termport_potens cap;

    chdev.ops.read_async = dev_read_async;
    chdev.ops.write = dev_write;

    memset(in_a, 0, sizeof(in_a)); memset(in_b, 0, sizeof(in_b));
    memset(out_a, 0, sizeof(out_a)); memset(out_b, 0, sizeof(out_b));
    rbuffer_init(&rb_in_a, in_a, HALF); rbuffer_init(&rb_in_b, in_b, HALF);
    rbuffer_init(&rb_out_a, out_a, HALF); rbuffer_init(&rb_out_b, out_b, HALF);

    memset(&term, 0, sizeof(term));
    term.chdev = &chdev;
    term.scratch_pad = scratch;
    term.line_in = (struct linebuffer){ &rb_in_b, &rb_in_a, 0, HALF };
    term.line_out = (struct linebuffer){ &rb_out_b, &rb_out_a, 0, HALF };
    term.iflags = data[0] | data[1] << 8;
    term.oflags = data[2] | data[3] << 8;
    term.lflags = data[4] | data[5] << 8;
    for (int i = 0; i < _NCCS; i++) term.cc[i] = data[6 + i];
    cap.term = &term;

    feed = data + 17;
    feed_left = size - 17;
    while (feed_left) {
        term_notify_data_avaliable(&cap);
        term.line_in.sflags = 0;
    }
    return 0;
}
