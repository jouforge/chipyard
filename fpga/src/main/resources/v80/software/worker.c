// One uncached mailbox and two independent data banks are shared with PF1
// DMA. Only the owner of a submitted request can change its descriptor.
#include <stdint.h>
#ifdef __linux__
#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

#define BANK0 0x100000000ULL
#define VECTOR_REGS 0x40010000ULL
#define MAX_WORDS (1u << 20)
enum state { EMPTY, READY, RUN, DONE, FAILED };
struct request {
    uint32_t state, words, seed, cookie, completed, destination;
    uint64_t elapsed;
};
static inline void fence(void) { __asm__ volatile ("fence iorw,iorw" ::: "memory"); }

#ifndef __linux__
static void uart_ready(void) {
    volatile uint32_t *uart = (void *)0x10020000UL;
    uart[6] = (50000000u + 57600u) / 115200u - 1u;
    uart[2] = 1;
    for (const char *p = "Chipyard V80 ready\r\n"; *p; p++) {
        while ((int32_t)uart[0] < 0) {}
        uart[0] = *p;
    }
}
#endif

int main(void) {
#ifdef __linux__
    int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) { perror("open /dev/mem"); return 1; }
    void *mailbox = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, BANK0);
    void *registers = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, VECTOR_REGS);
    close(fd);
    if (mailbox == MAP_FAILED || registers == MAP_FAILED) { perror("mmap V80"); return 1; }
#else
    void *mailbox = (void *)BANK0, *registers = (void *)VECTOR_REGS;
    uart_ready();
#endif
    volatile struct request *req = mailbox;
    volatile uint32_t *regs = registers;
    fence();
    req->state = READY;
    for (;;) {
        while (req->state != RUN) {
#ifdef __linux__
            usleep(1000);
#endif
        }
        fence();
        const uint32_t words = req->words, seed = req->seed, cookie = req->cookie;
        if (words == 0 || words > MAX_WORDS || req->destination > 1) {
            req->completed = cookie;
            fence();
            req->state = FAILED;
            continue;
        }
        regs[1] = seed;
        regs[2] = req->destination;
        fence();
        regs[3] = words;
        fence();
        uint32_t status;
        do { status = regs[0]; } while (status & 1);
        fence();
        req->elapsed = *(volatile uint64_t *)((uintptr_t)registers + 16);
        req->completed = cookie;
        fence();
        req->state = (status & 2) ? FAILED : DONE;
    }
}
