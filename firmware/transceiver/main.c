/* Transceiver firmware: boot-ready CAN, bounded half-duplex RF and diagnostic commands. */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "pico/rand.h"
#include "hello.h"
#include "device_registry.h"
#include "firmware_identity.h"
static uint32_t responder_boot;

#include "y24_gpio.h"
#include "clock_test.h"
#include "rx_test.h"
#include "bpsk_packet.h"
#include "rx_decode.h"
#include "rx_ping.h"
static rp_cache rx_ping_cache;
static bool uplink_pending;
static uint8_t uplink_ping[36];
static unsigned uplink_size;
#include "bpsk_emit.h"
#include "rf_bridge.h"
static void bpsk_test(unsigned drive) {
    static uint32_t sequence;
    size_t size=bpsk_frame(packet_frame,sizeof(packet_frame),responder_boot,
                           sequence++,(uint32_t)(time_us_64()/1000));
    if(!size)return;
    packet_frame_size=size;
    printf("[bpsk] prepared native transceiver heartbeat packet_hex=");
    for(unsigned i=43;i<81;i++)printf("%02x",packet_frame[i]);
    printf("\n");
    printf("[bpsk] drive_mA=%u\n",2*(drive+1));
    bool ok=clock_window_drive(true,false,bpsk_emit,drive);
    printf("[bpsk] complete=%u frame_bytes=%u TX=0\n",ok,(unsigned)size);
}

/* Diagnostic acquisition only: software paced, timestamps expose scheduling jitter.
 * Dump after verified clock shutdown, never while the LO is enabled. */
static uint16_t rx_samples[32768];
static unsigned rx_requested=4096;
static unsigned rx_count, rx_late;
static uint64_t rx_elapsed;
static bool rx_capture(void) {
    uint64_t start=time_us_64(), next=start;
    for (rx_count=0; rx_count<rx_requested; ++rx_count) {
        if (getchar_timeout_us(0)>=0) return false;
        while (time_us_64()<next) tight_loop_contents();
        if (time_us_64()-next>10) ++rx_late;
        rx_samples[rx_count]=adc_read();
        next+=125; /* 8kS/s nominal; enough for the ~2.1kHz analog LPF. */
    }
    rx_elapsed=time_us_64()-start;
    return true;
}
static uint64_t rx_decode_deadline;
static bool rx_decode_continue(void) {
    return time_us_64()<rx_decode_deadline && getchar_timeout_us(0)<0;
}
static void rx_test(bool lo, bool packet_capture) {
    rx_requested=packet_capture ? 32768 : 4096;
    rx_count=rx_late=0; rx_elapsed=0;
    printf("[rx_test] prepare lo=%u CLK1=145MHz tripler_target=435MHz max10s TX=0; any byte aborts\n",lo);
    bool ok=rx_window(lo,rx_capture);
    if (!ok) return; /* Do not label an incomplete/faulted capture valid. */
    unsigned low=4095,high=0; uint32_t sum=0;
    for(unsigned i=0;i<rx_count;++i) {
        if(rx_samples[i]<low)low=rx_samples[i];
        if(rx_samples[i]>high)high=rx_samples[i];
        sum+=rx_samples[i];
    }
    printf("[rx_adc] n=%u interval_us=125 elapsed_us=%llu late_gt10us=%u min=%u max=%u sum=%lu hex=",
           rx_count,(unsigned long long)rx_elapsed,rx_late,low,high,(unsigned long)sum);
    for(unsigned i=0;i<rx_count;++i)printf("%03x",rx_samples[i]);
    printf("\n");
    if(lo && packet_capture) {
        uint64_t expected=(uint64_t)(rx_requested-1)*125;
        if(rx_count!=rx_requested || rx_late || rx_elapsed+2000<expected ||
           rx_elapsed>expected+2000 || !low || high>=4095) {
            printf("[rx_decode] rejected capture timing or clipping\n");
            return;
        }
        rd_result result={0};uint64_t started=time_us_64();
        rx_decode_deadline=started+3000000;
        bool found=rd_decode(rx_samples,rx_count,&result,rx_decode_continue);
        printf("[rx_decode] found=%u elapsed_us=%llu diagnostic_only=1 dispatch=0",
               found,(unsigned long long)(time_us_64()-started));
        if(found) {
            printf(" sequence=%lu mixer_hz=%u packet_hex=",(unsigned long)result.sequence,result.frequency);
            for(unsigned i=0;i<result.size;i++)printf("%02x",result.packet[i]);
        }
        printf("\n");
        if(found && result.packet[W_KIND]==W_KINDS_COMMAND) {
            const char *status=rp_check(&rx_ping_cache,result.packet,result.size);
            if(!strcmp(status,"PING_ACCEPTED")){memcpy(uplink_ping,result.packet,result.size);uplink_size=result.size;uplink_pending=true;}
            printf("[rx_ping] outcome=%s epoch=%lu transaction=%lu ingress_only=1 forwarded=0 rf_reply=0\n",
                   status,(unsigned long)rd_u32(result.packet+W_TRANSACTION_EPOCH),
                   (unsigned long)rd_u32(result.packet+W_TRANSACTION_ID));
        }
    }
}

/* Data-input measurement only: never enables a clock or RF path. */
static void data_input_test(void) {
    gpio_put(10, false);
    gpio_put(11, false);
    gpio_put(16, false);
    if (!disable_clocks()) {
        printf("[data_test] refused: clock disable not verified\n");
        return;
    }
    printf("[data_test] 10Hz data pattern, max5s, TX/RX=0 clocks=off\n");
    uint64_t start = time_us_64();
    while (time_us_64() - start < 5000000) {
        if (getchar_timeout_us(0) >= 0) break;
        gpio_put(16, ((time_us_64() - start) / 50000) & 1u);
        sleep_ms(1);
    }
    gpio_put(16, false);
    bool disabled = disable_clocks();
    printf("[data_test] end data=0 TX/RX=0 clocks_disabled=%u\n", disabled);
}

/* SPI mode 0, with explicit chip-select setup/hold delays. */
#include "y24_can.h"
static bool hello_send(const uint8_t *wire,size_t size,uint32_t request,uint64_t deadline) {
    for(unsigned index=0;index<CF_FRAMES;index++) {
        cf_frame f;
        if(!cf_fragment(wire,size,CF_COMMS_ID,(uint16_t)request,index,&f) || !can_send_frame(&f,deadline))return false;
        if((index+1)*CF_CHUNK>=size)return true;
        sleep_ms(2);
    }
    return false;
}

#include "rf_service.h"
#include "uplink_service.h"

/* Console l=listen-only, n=receive with ACK; both bounded to ten seconds. */
static bool listen_a(bool acknowledge, bool reply_hello, bool forward_rf) {
    /* Single foreground owner; keep large CAN work buffers off the Pico stack. */
    static cf_reader fragments;memset(&fragments,0,sizeof(fragments));
    static uint8_t bridge_packet[BPSK_NATIVE_MAX];size_t bridge_size=0;uint32_t bridge_request=0;bool bridge_ready=false;
    bool reply_attempted = false, reply_ok = false;
    uint32_t reply_request = 0;
    uint8_t mode = acknowledge ? 0 : 0x60;
    if (!configuration_mode(can_read(14, 0x0e), can_read(14, 0x0f))) return false;
    if (can_read(14, 0x2a) != 0 || can_read(14, 0x29) != 0xf0 ||
        can_read(14, 0x28) != 0x86) return false;
    can_write(14, 0x2c, 0); can_write(14, 0x2d, 0);
    can_write(14, 0x60, 0x64); /* RX0 rollover into RX1. */
    can_write(14, 0x30, 0); can_write(14, 0x40, 0); can_write(14, 0x50, 0);
    if (!can_mode(14, mode)) return false;
    gpio_put(2, false); /* All TX buffers inactive before connecting to bus. */
    if(forward_rf)printf("[bridge] ARMED one IHU telemetry packet, max10s CAN wait, one RF burst\n");
    printf("[listen_A] START 500000bit/s 10s ACK=%u HELLO_reply=%u\n", acknowledge, reply_hello);
    uint64_t end = time_us_64() + 10000000;
    unsigned frames = 0;
    static uint8_t captured[CF_FRAMES][13];
    bool mode_ok = true;
    while (time_us_64() < end) {
        if(forward_rf && getchar_timeout_us(0)>=0)break;
        if ((can_read(14, 0x0e) & 0xe0) != mode) {mode_ok = false; break;}
        uint8_t flags = can_read(14, 0x2c);
        for (unsigned buffer = 0; buffer < 2; ++buffer) {
            if (!(flags & (1u << buffer))) continue;
            uint8_t base = buffer ? 0x71 : 0x61;
            uint8_t read_tx[15] = {3, base}, read_rx[15];
            gpio_put(14, false); sleep_us(2);
            spi_write_read_blocking(spi0, read_tx, read_rx, 15);
            sleep_us(2); gpio_put(14, true);
            if (frames < CF_FRAMES)
                for (unsigned i = 0; i < 13; ++i) captured[frames][i] = read_rx[i+2];
            can_modify(0x2c, (uint8_t)(1u<<buffer), 0);
            uint8_t *data = read_rx+2;
            if (((reply_hello && !reply_attempted) || forward_rf) && !(data[1]&0x18) &&
                !(data[4]&0x40) && (data[4]&15)<=8) {
                cf_frame f = {.id = (uint16_t)((data[0]<<3)|(data[1]>>5)), .size=data[4]&15};
                memcpy(f.data, data+5, f.size);
                if (cf_feed(&fragments, &f, CF_IHU_ID, (uint32_t)(time_us_64()/1000))) {
                    static uint8_t wire[UL_WIRE_MAX];
                    size_t size = reply_hello ? hello_response(&fragments, responder_boot, wire, &reply_request) : 0;
                    if(forward_rf)bridge_ready=bridge_telemetry(&fragments,bridge_packet,&bridge_size,&bridge_request);
                    if (size) {
                        reply_attempted = true;
                        reply_ok = hello_send(wire, size, reply_request, end);
                        if (!reply_ok) {mode_ok=false; break;}
                    }
                }
            }
            ++frames;
            if(bridge_ready)break;

        }
        if (!mode_ok || bridge_ready) break;
        sleep_ms(1);
    }
    gpio_put(2, true); /* Stop physical reception before changing modes. */
    uint8_t errors = can_read(14, 0x2d);
    bool restored = can_mode(14, 0x80);
    for (unsigned f = 0; f < frames && f < CF_FRAMES; ++f) {
        printf("[listen_A] raw");
        for (unsigned i = 0; i < 13; ++i) printf(" %02X", captured[f][i]);
        printf("\n");
    }
    printf("[listen_A] END frames=%u EFLG=%02X mode_ok=%u restored=%u\n",
           frames, errors, mode_ok, restored);
    if (reply_hello) printf("[hello_A] boot=%lu request=%lu attempted=%u tx_complete=%u\n",
                            (unsigned long)responder_boot, (unsigned long)reply_request,
                            reply_attempted, reply_ok);
    if(forward_rf) {
        if(!mode_ok || !restored || errors || !bridge_ready) {
            printf("[bridge] NO_RF accepted=%u errors=%02X\n",bridge_ready,errors);
            return mode_ok && restored;
        }
        printf("[bridge] CAN request=%lu packet_hex=",(unsigned long)bridge_request);
        for(unsigned i=0;i<bridge_size;i++)printf("%02x",bridge_packet[i]);
        printf("\n");
        packet_frame_size=bridge_frame(packet_frame,bridge_packet,bridge_size,bridge_request);
        if(!packet_frame_size)return false;
        bool sent=clock_window_drive(true,false,bpsk_emit,1);
        printf("[bridge] RF_complete=%u request=%lu TX=0 no_ground_ack=1\n",sent,(unsigned long)bridge_request);
        return sent;
    }
    return mode_ok && restored;
}

#ifndef TRANSCEIVER_UHF_STARTUP
#define TRANSCEIVER_UHF_STARTUP 0
#endif
#if TRANSCEIVER_UHF_STARTUP
#include "uhf_startup.h"
#endif

int main(void) {
    output(10, false); /* TX_ACTIVE: hardware mute asserted. */
    output(11, false); /* RX_ACTIVE */
    output(16, false); /* BPSK_DATA */
    output(8, false);  /* CAN_A_RESETn */
    output(9, false);  /* CAN_B_RESETn */
    output(2, true);   /* CAN_A_STBY */
    output(3, true);   /* CAN_B_STBY */
    output(14, true);  /* CAN_A_CSn */
    output(15, true);  /* CAN_B_CSn */
    output(6, false);  /* CAN_SPI_SCK */
    output(7, false);  /* CAN_SPI_MOSI */
    output(12, true);  /* 3V3_IND */
    gpio_init(4);      /* CAN_SPI_MISO remains input. */
    gpio_init(18);     /* CAN_A_INTn */
    gpio_init(19);     /* CAN_B_INTn */
    i2c_init(i2c0, 100000);
    gpio_set_function(20, GPIO_FUNC_I2C);
    gpio_set_function(21, GPIO_FUNC_I2C);
    /* Use board pull-ups; do not feed an unpowered board via internal pull-ups. */
    adc_init();
    adc_gpio_init(27);
    adc_select_input(1);
    stdio_init_all();
    responder_boot = get_rand_32();
    if (!responder_boot) responder_boot = 1;
    spi_init(spi0, 1000000);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(4, GPIO_FUNC_SPI);
    gpio_set_function(6, GPIO_FUNC_SPI);
    gpio_set_function(7, GPIO_FUNC_SPI);
    unsigned count = 0, startup_attempts = 0;
    uint8_t startup_last[4] = {0};
    bool startup_ready = wait_can_ready(&startup_attempts, startup_last);
    bool registers_ok = startup_ready && independent_registers();
    unsigned aloop = 6, bloop = 6; /* 6 = skipped after independent-register failure. */
    if (registers_ok) {
        aloop = loopback(14, 0xa1);
        if (aloop) gpio_put(8, false);
        bloop = loopback(15, 0xb2);
    }
    bool afailed = !registers_ok || aloop, bfailed = !registers_ok || bloop;
    if (afailed) gpio_put(8, false);
    if (bfailed) gpio_put(9, false);
    if(!afailed && !rf_bus_open())afailed=true;
    printf("[firmware] version=%s git=%s dirty=%u boot=%lu\n",FW_VERSION,FW_GIT,FW_DIRTY,(unsigned long)responder_boot);
#if TRANSCEIVER_UHF_STARTUP
    uhf_startup_radio_run(!afailed);
#endif
    while (true) {
        int command = getchar_timeout_us(0);
        if(command>=0 && command!='s' && command!='v' && !afailed && !rf_bus_close())afailed=true;
        if ((command == 'l' || command == 'n' || command == 'h') && !afailed) {
            if (!listen_a(command != 'l', command == 'h', false)) {gpio_put(2, true); gpio_put(8, false); afailed = true;}
        }
        if (command == 'a' && !afailed) {
            if(!rf_service_window(RF_TIMED)) {gpio_put(2,true);gpio_put(8,false);afailed=true;}
        }
        if (command == 'g' && !afailed) {
            if(!rf_service()) {gpio_put(2,true);gpio_put(8,false);afailed=true;}
        }
        if (command == 'f' && !afailed) {
            if(!listen_a(true,false,true)) {gpio_put(2,true);gpio_put(8,false);afailed=true;}
        }
        if (command == 's' || command == 'v') {
            printf("[firmware] version=%s git=%s dirty=%u boot=%lu\n",FW_VERSION,FW_GIT,FW_DIRTY,(unsigned long)responder_boot);
            clock_status();
        }
        if (command == 'r' || command == 'e' || command == 'R'){
            rx_test(command != 'e', command == 'R');
            if(uplink_pending && !uplink_forward())afailed=true;
        }
        if(command=='A' && !afailed && !uplink_auto_window())afailed=true;
        if(command=='V' && !afailed && !uplink_transmit_response())afailed=true;
        if (command == 'd') data_input_test();
        if (command == 'b') bpsk_test(0);
        if (command == 'B') bpsk_test(1);
        if (command == 'j' || command == 'k' || command == 'm') {
            unsigned drive = command == 'j' ? 1 : command == 'k' ? 2 : 3;
            printf("[phase_drive] drive_mA=%u r16=%02X ten100ms states, 1s RF, timer mute2s\n",
                   2*(drive+1), 0x4c|drive);
            (void)clock_window_drive(true,false,phase_hold_emit,drive);
        }
        if (command == 'q') {
            printf("[phase_pll] nominal437.5MHz PLL875MHz ratio35 drive4mA, 1s RF, timer mute2s\n");
            (void)clock_window_drive(true,true,phase_hold_emit,1);
        }
        if (command == 'p') {
            printf("[phase_hold] ten alternating 100ms states, 1s RF, timer mute2s\n");
            (void)clock_window_run(true,false,phase_hold_emit);
        }
        if (command == 'c') {
            printf("[clock_test] preparing CLK0 10MHz, max 10s, TX/RX=0; any input aborts\n");
            (void)clock_test();
        }
        if (command == 't') {
            printf("[tx_tone] preparing 437MHz CW target, max 10s; any input aborts\n");
            (void)tx_tone_test();
        }
        if (command == 'u') {
            printf("[tx_tone] preparing 437.5MHz comparison, PLL ratio35, max10s\n");
            (void)tx_comparison_test();
        }
        if (command == '6' || command == '8' || command == '0') {
            unsigned pf = command == '0' ? 10 : (unsigned)(command - '0');
            printf("[clock_load] preparing temporary %upF, muted 10MHz, max10s\n", pf);
            (void)clock_load_test(pf);
        }
        if(!afailed && (can_read(14,0x0e)&0xe0)==0x80 && !rf_bus_open())afailed=true;
        bool clocks_disabled = disable_clocks();
        afailed |= !clocks_disabled;
        uint8_t as = can_read(14, 0x0e), ac = can_read(14, 0x0f);
        uint8_t bs = can_read(15, 0x0e), bc = can_read(15, 0x0f);
        bool aok = (as&0xe0)==0 && (ac&0xe0)==0, bok = configuration_mode(bs, bc);
        /* Unexpected state is latched safe until the next reboot. */
        afailed |= !aok; bfailed |= !bok;
        if (afailed) gpio_put(8, false);
        if (bfailed) gpio_put(9, false);
        printf("[y24-safe-v30] #%u TX=0 RX=0 CAN_A=listen CAN_B=standby "
               "Si5351_disable=%s ADC1_raw=%u\n", ++count,
               clocks_disabled ? "verified_0xFF" : "NOT_VERIFIED",
               (unsigned)adc_read());
        printf("[can] A STAT=%02X CTRL=%02X %s; B STAT=%02X CTRL=%02X %s\n",
               as, ac, !afailed ? "NORMAL" : "FAIL_RESET_HELD",
               bs, bc, !bfailed ? "CONFIG" : "FAIL_RESET_HELD");
        printf("[startup] ready=%u attempts=%u last_A=%02X/%02X last_B=%02X/%02X\n",
               startup_ready, startup_attempts, startup_last[0], startup_last[1], startup_last[2], startup_last[3]);
        printf("[selftest] independent_registers=%s loopback_A=%u loopback_B=%u (0=PASS)\n",
               registers_ok ? "PASS" : "FAIL", aloop, bloop);
        for (unsigned k = 0; k < 2; ++k) {
            printf("[loop_rx_%c]", k ? 'B' : 'A');
            for (unsigned j = 0; j < 13; ++j) printf(" %02X", loop_received[k][j]);
            printf("\n");
        }
        uint64_t idle_end=time_us_64()+1000000;
        while(time_us_64()<idle_end) {
            if(!afailed && (!can_idle_poll() || (rf_queue.count && (!rf_service_window(RF_ON_DEMAND) || !rf_bus_open())))) {
                afailed=true;gpio_put(2,true);gpio_put(8,false);
            }
            sleep_ms(1);
        }
    }
}
