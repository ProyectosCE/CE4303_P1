#!/usr/bin/env bash
set -euo pipefail

SCHED_TEST_DIR="test/scheduler"
SCHED_GEN_DIR="${SCHED_TEST_DIR}/generated"
SCHED_LOG_DIR="${SCHED_TEST_DIR}/logs"
SCHED_REPORT_DIR="${SCHED_TEST_DIR}/reports"

PC_SIM="./bin/pc_sim"
TEST_TIMEOUT_SECONDS=5

mkdir -p "${SCHED_GEN_DIR}" "${SCHED_LOG_DIR}" "${SCHED_REPORT_DIR}"

if [ ! -x "${PC_SIM}" ]; then
    echo "ERROR: ${PC_SIM} no existe o no es ejecutable."
    echo "Ejecutá: make pc_sim"
    exit 1
fi

passed=0
failed=0
timed_out=0

for cfg in "${SCHED_GEN_DIR}"/*.ini; do
    name="$(basename "${cfg}" .ini)"
    log_file="${SCHED_LOG_DIR}/${name}.log"
    report_file="${SCHED_REPORT_DIR}/${name}.report"

    echo "=== TEST LINUX: ${name} ==="

    cp "${cfg}" app_config.ini

    set +e
    timeout "${TEST_TIMEOUT_SECONDS}s" "${PC_SIM}" > "${log_file}" 2>&1
    sim_status=$?
    set -e

    if [ "${sim_status}" -eq 124 ]; then
        echo "${name}: ERROR timeout después de ${TEST_TIMEOUT_SECONDS}s"
        {
            echo "TEST: ${name}"
            echo "STATUS: TIMEOUT"
            echo "TIMEOUT_SECONDS: ${TEST_TIMEOUT_SECONDS}"
            echo ""
            echo "DIAGNOSTICO:"
            echo "- La simulación no terminó dentro del tiempo límite."
            echo "- Se continúa con la siguiente prueba."
        } > "${report_file}"

        timed_out=$((timed_out + 1))
        failed=$((failed + 1))
        continue
    fi

    if [ "${sim_status}" -ne 0 ]; then
        echo "${name}: ERROR pc_sim terminó con exit=${sim_status}"
        {
            echo "TEST: ${name}"
            echo "STATUS: ERROR"
            echo "EXIT_CODE: ${sim_status}"
            echo ""
            echo "DIAGNOSTICO:"
            echo "- pc_sim terminó con error."
            echo "- Revisar el log correspondiente."
        } > "${report_file}"

        failed=$((failed + 1))
        continue
    fi

    set +e
    python3 "${SCHED_TEST_DIR}/verify_scheduler.py" \
        --config "${cfg}" \
        --log "${log_file}" \
        --report "${report_file}"
    verify_status=$?
    set -e

    if [ "${verify_status}" -eq 0 ]; then
        passed=$((passed + 1))
    else
        failed=$((failed + 1))
    fi
done

echo
echo "Tests Linux finalizados."
echo "Pasaron:  ${passed}"
echo "Fallaron: ${failed}"
echo "Timeouts: ${timed_out}"
echo "Logs:     ${SCHED_LOG_DIR}"
echo "Reportes: ${SCHED_REPORT_DIR}"

if [ "${failed}" -ne 0 ]; then
    exit 1
fi