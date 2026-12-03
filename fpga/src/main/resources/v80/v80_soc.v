// Verilog module reference for the Vivado IP Integrator block design.
module v80_soc (
    (* X_INTERFACE_PARAMETER = "ASSOCIATED_BUSIF M_MEM:M_DATA, ASSOCIATED_RESET aresetn" *)
    input wire clk,
    input wire aresetn,
    input wire [3:0] control,
    output wire [31:0] status,
    input wire uart_rx,
    output wire uart_tx,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWVALID" *)
    output wire mem_awvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWREADY" *)
    input wire mem_awready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWID" *)
    output wire [3:0] mem_awid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWADDR" *)
    output wire [47:0] mem_awaddr,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWLEN" *)
    output wire [7:0] mem_awlen,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWSIZE" *)
    output wire [2:0] mem_awsize,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWBURST" *)
    output wire [1:0] mem_awburst,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWLOCK" *)
    output wire mem_awlock,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWCACHE" *)
    output wire [3:0] mem_awcache,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWPROT" *)
    output wire [2:0] mem_awprot,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM AWQOS" *)
    output wire [3:0] mem_awqos,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM WVALID" *)
    output wire mem_wvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM WREADY" *)
    input wire mem_wready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM WDATA" *)
    output wire [63:0] mem_wdata,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM WSTRB" *)
    output wire [7:0] mem_wstrb,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM WLAST" *)
    output wire mem_wlast,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM BVALID" *)
    input wire mem_bvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM BREADY" *)
    output wire mem_bready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM BID" *)
    input wire [3:0] mem_bid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM BRESP" *)
    input wire [1:0] mem_bresp,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARVALID" *)
    output wire mem_arvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARREADY" *)
    input wire mem_arready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARID" *)
    output wire [3:0] mem_arid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARADDR" *)
    output wire [47:0] mem_araddr,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARLEN" *)
    output wire [7:0] mem_arlen,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARSIZE" *)
    output wire [2:0] mem_arsize,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARBURST" *)
    output wire [1:0] mem_arburst,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARLOCK" *)
    output wire mem_arlock,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARCACHE" *)
    output wire [3:0] mem_arcache,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARPROT" *)
    output wire [2:0] mem_arprot,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM ARQOS" *)
    output wire [3:0] mem_arqos,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM RVALID" *)
    input wire mem_rvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM RREADY" *)
    output wire mem_rready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM RID" *)
    input wire [3:0] mem_rid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM RDATA" *)
    input wire [63:0] mem_rdata,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM RRESP" *)
    input wire [1:0] mem_rresp,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_MEM RLAST" *)
    input wire mem_rlast,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWVALID" *)
    output wire data_awvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWREADY" *)
    input wire data_awready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWID" *)
    output wire [3:0] data_awid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWADDR" *)
    output wire [47:0] data_awaddr,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWLEN" *)
    output wire [7:0] data_awlen,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWSIZE" *)
    output wire [2:0] data_awsize,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWBURST" *)
    output wire [1:0] data_awburst,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWLOCK" *)
    output wire data_awlock,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWCACHE" *)
    output wire [3:0] data_awcache,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWPROT" *)
    output wire [2:0] data_awprot,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA AWQOS" *)
    output wire [3:0] data_awqos,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA WVALID" *)
    output wire data_wvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA WREADY" *)
    input wire data_wready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA WDATA" *)
    output wire [63:0] data_wdata,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA WSTRB" *)
    output wire [7:0] data_wstrb,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA WLAST" *)
    output wire data_wlast,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA BVALID" *)
    input wire data_bvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA BREADY" *)
    output wire data_bready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA BID" *)
    input wire [3:0] data_bid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA BRESP" *)
    input wire [1:0] data_bresp,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARVALID" *)
    output wire data_arvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARREADY" *)
    input wire data_arready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARID" *)
    output wire [3:0] data_arid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARADDR" *)
    output wire [47:0] data_araddr,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARLEN" *)
    output wire [7:0] data_arlen,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARSIZE" *)
    output wire [2:0] data_arsize,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARBURST" *)
    output wire [1:0] data_arburst,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARLOCK" *)
    output wire data_arlock,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARCACHE" *)
    output wire [3:0] data_arcache,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARPROT" *)
    output wire [2:0] data_arprot,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA ARQOS" *)
    output wire [3:0] data_arqos,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA RVALID" *)
    input wire data_rvalid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA RREADY" *)
    output wire data_rready,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA RID" *)
    input wire [3:0] data_rid,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA RDATA" *)
    input wire [63:0] data_rdata,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA RRESP" *)
    input wire [1:0] data_rresp,
    (* X_INTERFACE_INFO = "xilinx.com:interface:aximm:1.0 M_DATA RLAST" *)
    input wire data_rlast
);
  wire tdo;
  wire [1:0] profile;
  wire running;

  // Bit 6 advertises the full HBM map on either HBM data profile.
  assign status = {24'h435938, 1'b0, profile[1], profile, 2'b0, running, tdo};

  V80FPGATestHarness rocket (
    .clock(clk),
    .reset(!aresetn),
    .run(control[0]),
    .running(running),
    .uartRx(uart_rx),
    .uartTx(uart_tx),
    .tck(control[1]),
    .tms(control[2]),
    .tdi(control[3]),
    .tdo(tdo),
    .profile(profile),
    .mem_aw_valid(mem_awvalid),
    .mem_aw_ready(mem_awready),
    .mem_aw_bits_id(mem_awid),
    .mem_aw_bits_addr(mem_awaddr),
    .mem_aw_bits_len(mem_awlen),
    .mem_aw_bits_size(mem_awsize),
    .mem_aw_bits_burst(mem_awburst),
    .mem_aw_bits_lock(mem_awlock),
    .mem_aw_bits_cache(mem_awcache),
    .mem_aw_bits_prot(mem_awprot),
    .mem_aw_bits_qos(mem_awqos),
    .mem_w_valid(mem_wvalid),
    .mem_w_ready(mem_wready),
    .mem_w_bits_data(mem_wdata),
    .mem_w_bits_strb(mem_wstrb),
    .mem_w_bits_last(mem_wlast),
    .mem_b_valid(mem_bvalid),
    .mem_b_ready(mem_bready),
    .mem_b_bits_id(mem_bid),
    .mem_b_bits_resp(mem_bresp),
    .mem_ar_valid(mem_arvalid),
    .mem_ar_ready(mem_arready),
    .mem_ar_bits_id(mem_arid),
    .mem_ar_bits_addr(mem_araddr),
    .mem_ar_bits_len(mem_arlen),
    .mem_ar_bits_size(mem_arsize),
    .mem_ar_bits_burst(mem_arburst),
    .mem_ar_bits_lock(mem_arlock),
    .mem_ar_bits_cache(mem_arcache),
    .mem_ar_bits_prot(mem_arprot),
    .mem_ar_bits_qos(mem_arqos),
    .mem_r_valid(mem_rvalid),
    .mem_r_ready(mem_rready),
    .mem_r_bits_id(mem_rid),
    .mem_r_bits_data(mem_rdata),
    .mem_r_bits_resp(mem_rresp),
    .mem_r_bits_last(mem_rlast),
    .data_aw_valid(data_awvalid),
    .data_aw_ready(data_awready),
    .data_aw_bits_id(data_awid),
    .data_aw_bits_addr(data_awaddr),
    .data_aw_bits_len(data_awlen),
    .data_aw_bits_size(data_awsize),
    .data_aw_bits_burst(data_awburst),
    .data_aw_bits_lock(data_awlock),
    .data_aw_bits_cache(data_awcache),
    .data_aw_bits_prot(data_awprot),
    .data_aw_bits_qos(data_awqos),
    .data_w_valid(data_wvalid),
    .data_w_ready(data_wready),
    .data_w_bits_data(data_wdata),
    .data_w_bits_strb(data_wstrb),
    .data_w_bits_last(data_wlast),
    .data_b_valid(data_bvalid),
    .data_b_ready(data_bready),
    .data_b_bits_id(data_bid),
    .data_b_bits_resp(data_bresp),
    .data_ar_valid(data_arvalid),
    .data_ar_ready(data_arready),
    .data_ar_bits_id(data_arid),
    .data_ar_bits_addr(data_araddr),
    .data_ar_bits_len(data_arlen),
    .data_ar_bits_size(data_arsize),
    .data_ar_bits_burst(data_arburst),
    .data_ar_bits_lock(data_arlock),
    .data_ar_bits_cache(data_arcache),
    .data_ar_bits_prot(data_arprot),
    .data_ar_bits_qos(data_arqos),
    .data_r_valid(data_rvalid),
    .data_r_ready(data_rready),
    .data_r_bits_id(data_rid),
    .data_r_bits_data(data_rdata),
    .data_r_bits_resp(data_rresp),
    .data_r_bits_last(data_rlast)
  );
endmodule
