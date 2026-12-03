// Boot the board's generated Rocket RTL with the TestChipIP AXI memory model.
#include "Vv80_soc.h"
#include "mm.h"
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/mman.h>

constexpr uint64_t gib = 1ULL << 30;
constexpr uint64_t ddr = 0x60000000000ULL;
constexpr uint64_t hbm = 0x4000000000ULL;

// AXI bundle field names come from the Verilog module-reference interface.
#define PORT(d, p)                                                                                      \
    {                                                                                                   \
        d.p##_arvalid, d.p##_arready, d.p##_araddr, d.p##_arid,  d.p##_arsize, d.p##_arlen,             \
        d.p##_awvalid, d.p##_awready, d.p##_awaddr, d.p##_awid,  d.p##_awsize, d.p##_awlen,             \
        d.p##_wvalid,  d.p##_wready,  d.p##_wstrb,  d.p##_wdata, d.p##_wlast,  d.p##_rvalid,            \
        d.p##_rready,  d.p##_rdata,   d.p##_rlast,  d.p##_rid,   d.p##_rresp,  d.p##_bvalid,            \
        d.p##_bready,  d.p##_bid,     d.p##_bresp}

struct Port {
    CData &arvalid, &arready;
    QData &araddr;
    CData &arid, &arsize, &arlen;
    CData &awvalid, &awready;
    QData &awaddr;
    CData &awid, &awsize, &awlen;
    CData &wvalid, &wready, &wstrb;
    QData &wdata;
    CData &wlast;
    CData &rvalid, &rready;
    QData &rdata;
    CData &rlast, &rid, &rresp;
    CData &bvalid, &bready, &bid, &bresp;
};

struct Memory {
    static backing_data_t allocate(size_t size) {
        void *p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (p == MAP_FAILED)
            throw std::runtime_error("reserving simulated RAM");
        return {static_cast<uint8_t *>(p), size};
    }
    Memory(Port port, uint64_t first, size_t banks = 1)
        : port(port), first(first), backing(allocate(banks * gib)),
          axi(0, backing.size, 8, 64, backing) {}

    uint64_t offset(uint64_t address, bool valid) const {
        if (!valid)
            return 0;
        if (address >= first && address - first < backing.size)
            return address - first;
        throw std::runtime_error("Rocket AXI address outside configured memory windows");
    }
    void drive() {
        port.arready = axi.ar_ready();
        port.awready = axi.aw_ready();
        port.wready = axi.w_ready();
        port.rvalid = axi.r_valid();
        port.rid = axi.r_id();
        port.rlast = axi.r_last();
        port.rresp = axi.r_resp();
        std::memcpy(&port.rdata, axi.r_data(), sizeof(port.rdata));
        port.bvalid = axi.b_valid();
        port.bid = axi.b_id();
        port.bresp = axi.b_resp();
    }
    void tick(bool reset) {
        if (first == hbm && !reset) {
            outstanding += (port.arvalid && port.arready) + (port.awvalid && port.awready);
            outstanding -= (port.rvalid && port.rready && port.rlast) + (port.bvalid && port.bready);
            if (outstanding < 0 || outstanding > 1)
                throw std::runtime_error("HBM AXI burst limit violated");
        }
        axi.tick(reset, port.arvalid, offset(port.araddr, port.arvalid), port.arid, port.arsize,
                 port.arlen, port.awvalid, offset(port.awaddr, port.awvalid), port.awid, port.awsize,
                 port.awlen, port.wvalid, port.wstrb, &port.wdata, port.wlast, port.rready, port.bready);
    }
    Port port;
    uint64_t first;
    backing_data_t backing;
    mm_magic_t axi;
    int outstanding = 0;
};

class Serial {
  public:
    void tick(uint64_t cycle, bool tx) {
        if (bit == -1) {
            if (!tx) {
                next = cycle + 651;
                bit = 0;
                byte = 0;
            }
        } else if (cycle == next) {
            if (bit < 8) {
                byte |= static_cast<unsigned>(tx) << bit++;
                next += 434;
            } else {
                if (!tx)
                    throw std::runtime_error("UART framing error");
                std::cout << static_cast<char>(byte) << std::flush;
                if (line.find("Linux version ") != std::string::npos)
                    linux_banner = true;
                if (byte == '\n') {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    bare_pass |= line == "V80 bare RAM PASS";
                    linux_pass |= line == "V80 Linux RAM PASS";
                    gemmini_pass |= line == "V80 Gemmini INT8 DMA PASS";
                    failed |= line == "V80 bare RAM FAIL" || line == "V80 Linux RAM FAIL" ||
                              line == "V80 Gemmini INT8 DMA FAIL";
                    line.clear();
                } else {
                    line += static_cast<char>(byte);
                }
                bit = -1;
            }
        }
    }
    bool linux_banner = false, bare_pass = false, linux_pass = false, gemmini_pass = false, failed = false;

  private:
    uint64_t next = 0;
    unsigned byte = 0;
    int bit = -1;
    std::string line;
};

int main(int argc, char **argv) {
    if (argc != 3 || (std::string(argv[1]) != "linux" && std::string(argv[1]) != "bare" &&
                      std::string(argv[1]) != "gemmini")) {
        std::cerr << "usage: v80-boot {linux|bare|gemmini} flat-payload\n";
        return 2;
    }
    const bool linux_guest = std::string(argv[1]) == "linux";
    const bool gemmini_guest = std::string(argv[1]) == "gemmini";
    VerilatedContext context;
    context.commandArgs(argc, argv);
    Vv80_soc dut(&context);
    dut.control = 0;
    dut.aresetn = 0;
    dut.clk = 0;
    dut.uart_rx = 1;
    dut.eval();
    unsigned profile = (dut.status >> 4) & 3;
    if ((dut.status >> 8) != 0x435939 || (profile != 1 && profile != 3))
        throw std::runtime_error("invalid native V80 profile");
    Memory ram(PORT(dut, mem), profile == 3 ? hbm : ddr, 32);
    std::ifstream image(argv[2], std::ios::binary | std::ios::ate);
    auto bytes = image.tellg();
    if (bytes <= 0 || bytes > static_cast<std::streamoff>(ram.backing.size))
        throw std::runtime_error("invalid flat payload");
    image.seekg(0);
    image.read(reinterpret_cast<char *>(ram.backing.data), bytes);
    if (!image)
        throw std::runtime_error("loading flat payload");
    Serial serial;
    // Allow two simulated minutes for the complete Linux initramfs and its services.
    const uint64_t max_cycles = linux_guest ? 120ULL * 50000000 : 500000000;
    for (uint64_t cycle = 0; cycle < max_cycles && !context.gotFinish(); ++cycle) {
        if (cycle == 16)
            dut.aresetn = 1;
        if (cycle == 32)
            dut.control = 1;
        dut.clk = 0;
        ram.drive();
        dut.eval();
        ram.tick(!dut.aresetn);
        context.timeInc(10000);
        dut.clk = 1;
        dut.eval();
        context.timeInc(10000);
        serial.tick(cycle, dut.uart_tx);
        if (serial.failed)
            throw std::runtime_error("guest RAM self-test failed");
        if ((linux_guest && serial.linux_banner && serial.linux_pass) ||
            (gemmini_guest && serial.gemmini_pass) ||
            (!linux_guest && !gemmini_guest && serial.bare_pass)) {
            std::cout << "\nPASS profile=" << profile << " guest=" << argv[1] << " cycles=" << cycle
                      << '\n';
            dut.final();
            return 0;
        }
    }
    std::cerr << "V80 boot or worker timed out\n";
    return 1;
}
