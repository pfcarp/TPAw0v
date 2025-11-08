/*
    Brief: adapted from start_etr.c, this demo also illustrates
        how to emit Event Packet in trace stream when a user-chosen PMU event happens for a user-defined number of times.

    This demo should run on ZCU102/Kria board as long as the APU has linux running.

    Author: Weifan Chen
    Date: 2024-08-20
*/

/*
    Some observations:
        The address range can toggle the trace-on and trace-off.
        However, the emit of Event Packet is independent of the trace-on/trace-off state.
        When the event occurs, the ETM will send synchronization plus event packet.

        This demo the poller does NOT attempt to flush the TMC at all.
        It's unclear whether the real-time property is preserved.
*/


#define _GNU_SOURCE
#include <stdio.h>
#include <sys/wait.h>
#include "common.h"
#include "pmu_event.h"
#include "cs_etm.h"
#include "cs_config.h"
#include "cs_soc.h"

extern volatile ETM_interface *etms[4];
extern volatile TMC_interface *tmc2;
extern volatile TMC_interface *tmc3;
int sram_is_empty() {
    return (tmc2->status & (0x1 << 4)) >> 4;
}

int tmc2_is_ready() {
    return (tmc2->status & (0x1 << 2)) >> 2;
}

int all_read() {
    return tmc2->ram_read_pt == tmc2->ram_write_pt;
}

void read_trace_data_from_SRAM()
{
    printf("\nDumping trace data from SRAM\n");
    tmc_disable(tmc2);
    while(!tmc2_is_ready());
    while(!all_read()) {
        uint32_t data = tmc2->ram_read_data;
        if (data != 0xffffffff) {
            printf("0x%08x\n", data);
        }
    }
}

int main(int argc, char *argv[])
{
    printf("Vanilla ZCU102 self-host trace demo.\n");
    printf("Build: on %s at %s\n\n", __DATE__, __TIME__);

    pid_t target_pid;
    int NumEtm=4;

    // Disabling all cpuidle. Access the ETM of an idled core will cause a hang.
    linux_disable_cpuidle();

    // Pin to the 4-th core, because we will use 1st core to run the target application.
    pin_to_core(3);

    // uint64_t buf_addr = 0x00FFFC0000;  //OCM
    // uint32_t buf_size = 1024 * 256;

    //cs_config_etr_mp(buf_addr, buf_size);
    cs_config_SRAM_mod();

    // enable PMU architectural event export
    config_pmu_enable_export();

    // prepare the trace data buffer
    // clear_buffer(buf_addr, buf_size);

    // initialize ETM
    for(int i=0; i<NumEtm; i++){ // wait a bit before enabling ETM to make sure the counter is set up
        config_etm_n(etms[i], 0, i+1);
    }

    // fork a child to execute the target application.
    for (int i = 0; i < NumEtm; i++)
    {
        target_pid = fork();
        if (target_pid == 0)
        {
            pin_to_core(i);
            uint64_t child_pid = (uint64_t) getpid();

            // further configure ETM. So that it will only trace the process with pid == child_pid/target_pid
            etm_set_contextid_cmp(etms[i], child_pid);
            etm_register_range(etms[i], 0x400000, 0x500000, 1); // only trace the control flow in this range


            //etm_register_pmu_event(etms[0], L2D_CACHE_REFILL_T);
            
            // choose one example to run
            //      example 1: use one counter (16-bit)
            //etm_example_single_counter_fire_event(etms[0], L2D_CACHE_REFILL_T, 65535); // 65535 is the max value for a 16-bit counter

            //      example 2: use two counters to form a 32 bit counter
            //etm_example_large_counter_fire_event(etms[0], L2D_CACHE_REFILL_T, 3100);

            //     example 3: test, use a large counter to see how fast it can emit event packet
            //etm_example_large_counter_rapid_fire_pos(etms[0], 0, 50000);

            // Enable ETM, start trace session
            etm_enable(etms[i]);
            
            // execute target application
            execl("./hello_ETM", "hello_ETM", NULL);
            perror("execl failed. Target application failed to start.");
            exit(1);
        }
        else if (target_pid < 0)
        {
            perror("fork");
            return 1;
        }
    }

    // wait for target application to finish
    int status;
    waitpid(target_pid, &status, 0);
    // sleep(1); // wait a bit to make sure all trace data is written to SRAM


    // Disable ETM, our trace session is done.
    for(int i=0; i<NumEtm; i++){ // wait a bit before enabling ETM to make sure the counter is set up
        etm_disable(etms[i]);
    }

    // drain the TMC3 (ETR) and write the trace data to files
    // tmc_drain_data(tmc3);
    // tmc_drain_data(tmc2);
    //tmc_drain_data_canonical(tmc3);
    //read_trace_data_from_SRAM();

    tpiuReset();

    

    return 0;
}
