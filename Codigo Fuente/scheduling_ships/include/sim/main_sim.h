#ifndef SIM_MAIN_SIM_H
#define SIM_MAIN_SIM_H

#ifndef PC_SIM_DEFAULT_CONFIG_PATH
#define PC_SIM_DEFAULT_CONFIG_PATH "config/simulation.json"
#endif

#ifndef PC_SIM_MAX_TICKS
#define PC_SIM_MAX_TICKS 100000
#endif

int pc_sim_run(
    const char* config_path,
    int max_ticks
);

#endif