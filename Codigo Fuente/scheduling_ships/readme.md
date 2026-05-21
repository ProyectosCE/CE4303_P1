# Scheduling Ships

Este proyecto implementa un sistema de calendarización de barcos (threads simulados) utilizando una arquitectura separada entre lógica y hardware, permitiendo ejecutar el sistema tanto en un ESP32 como en una simulación en PC.

---

# Arquitectura del Proyecto

El proyecto está dividido en tres capas principales:

```

OS (C puro)
↓
API (interface.h)
↓
Implementación (ESP32 o SIM)

```

---

## Estructura del proyecto

```

scheduling_ships/
├── platformio.ini
├── src/
│   ├── main.cpp                ← Entry point ESP32 (Arduino)
│   │
│   ├── os/                    ← Lógica del sistema (C puro)
│   │   ├── app_config.c        ← Archivo tipo init (parámetros)
│   │   ├── app_config.h
│   │   ├── app.c               ← Orquestación por ticks
│   │   ├── app.h
│   │   ├── canal.c             ← Recurso compartido (ejecución)
│   │   ├── canal.h
│   │   ├── dispatcher.c        ← Cambio de contexto/dispatch
│   │   ├── dispatcher.h
│   │   ├── os_log.c            ← Logging interno OS (español)
│   │   ├── os_log.h
│   │   ├── pcb.c               ← PCB (Process Control Block)
│   │   ├── pcb.h
│   │   ├── queue.c             ← Cola circular
│   │   ├── queue.h
│   │   ├── scheduler.c         ← Scheduler (políticas)
│   │   ├── scheduler.h
│   │   ├── ship.c              ← Modelo de barco
│   │   └── ship.h
│   │
│   └── platform/
│       ├── interface.h        ← API abstracta
│       └── esp32/
│           └── platform_esp32.cpp ← Implementación real (hardware)
│
├── sim/
│   ├── main_sim.c             ← Entry point simulación
│   └── platform_sim.c         ← Implementación simulada

```

---

# Filosofía de diseño

- La lógica del sistema (`os/`) está escrita en **C puro**
- NO depende de Arduino ni de hardware
- Toda interacción con hardware pasa por `interface.h`
- Existen dos implementaciones:
  - ESP32 (hardware real)
  - SIM (ejecución en PC)

---

# Reglas importantes

1. El código en `os/`:
   - NO debe usar `Serial`, `delay`, GPIO, etc.
   - SOLO usa funciones definidas en `interface.h`

2. Toda funcionalidad nueva:
   - Debe agregarse primero en `interface.h`
   - Luego implementarse en:
     - `platform/esp32/`
     - `sim/`

3. La lógica debe funcionar igual en:
   - ESP32
   - Simulación

---

# Configuración (archivo tipo init)

Los parámetros del experimento (cantidad de barcos, arribos, política de calendarización, quantum de RR, etc.)
se definen en:

- [src/os/app_config.c](src/os/app_config.c)

## Configuración por archivo INI

Un solo archivo en el repositorio:

- [data/app_config.ini](data/app_config.ini)

**PC (simulador):** desde la raíz del proyecto, `make pc_sim` y `make run` (o `./bin/pc_sim`). El sistema lee `data/app_config.ini`.

**ESP32:** el firmware incluye una copia embebida de `data/app_config.ini` (funciona sin `uploadfs`). Para cambiar la config sin recompilar, editar el INI y ejecutar `pio run -t uploadfs` (en flash queda como `/app_config.ini`; tiene prioridad sobre la copia embebida). Tras cambiar código C, `pio run -t upload`.

Si el archivo no existe o no se puede leer, se usan los defaults compilados.

La lógica principal no debe tocarse para cambiar estos valores.

Además, el sistema aplica valores por defecto automáticamente si el usuario
ingresa parámetros inválidos (por ejemplo, política inválida, quantum <= 0,
velocidad <= 0, etc.).

---

# Cómo abrir el proyecto en VS Code (PlatformIO)

## 1. Instalar herramientas necesarias

- Instalar Visual Studio Code
- Instalar extensión **PlatformIO IDE** (de PlatformIO)

---

## 2. Abrir el proyecto

1. Abrir VS Code
2. Seleccionar:

   File → Open Folder

3. Abrir la carpeta:

```

Codigo Fuente/scheduling_ships/

```

IMPORTANTE: Debe abrirse esta carpeta (donde está `platformio.ini`)

---

## 3. Esperar configuración automática

- PlatformIO descargará:
  - toolchains
  - framework de ESP32
  - dependencias

Esto puede tardar unos minutos la primera vez.

---

# Uso de PlatformIO en VS Code

En la barra inferior de VS Code se verán los botones de PlatformIO:

- ✔ Build (compilar)
- → Upload (subir a la placa)
- Serial Monitor

---

# Compilar para ESP32

1. Conectar la ESP32 por USB
2. Presionar botón:

✔ **Build**

Esto solo compila (no sube nada)

---

# Subir código al ESP32 (Upload)

Debido al ESP32-S3, puede requerir modo manual.

## Secuencia recomendada:

1. Mantener presionado botón **BOOT**
2. Presionar botón **EN (Reset)**
3. Soltar **EN**
4. Soltar **BOOT**
5. Inmediatamente presionar **Upload** en PlatformIO

---

# Monitor Serial

Para ver la salida:

1. Presionar y soltar el botón **EN (RESET)** de la placa una vez

2. Presionar botón:

**Serial Monitor**

3. Esperar la impresión en el monitor serial.

---

## Resultado esperado

```

App init
App loop ejecutando...
App loop ejecutando...
...

```

---

# 💻 Ejecución en SIM (PC)

## Compilar

Desde la carpeta `scheduling_ships/`:

```bash
gcc -std=c99 -Isrc/platform src/os/*.c sim/platform_sim.c sim/main_sim.c -o sim_app
````

## Ejecutar

```bash
./sim_app
```

---

# Descripción por archivo (src/)

Esta sección describe el rol de cada archivo (enfocado en los `.c`).

- src/os/app_config.c: archivo "init" editable por el usuario; define barcos, arribos, política y parámetros globales.
- src/os/app.c: orquesta el sistema por ticks; libera tareas por arribo, consulta preempción, despacha y avanza el canal.
- src/os/scheduler.c: implementa las políticas de calendarización (FIFO/PRIORITY/SJF/SRTN/EDF/RR) y el control de admisión EDF.
- src/os/dispatcher.c: encapsula el cambio de contexto; re-encola el proceso preemptado y despacha el siguiente.
- src/os/canal.c: modela el recurso compartido (canal) y simula ejecución (decremento de thread.remaining_time).
- src/os/pcb.c: crea e inicializa el PCB; mantiene parámetros de RT (EDF) y contabilidad de quantum.
- src/os/queue.c: cola circular para almacenar punteros a PCB (estructura base del scheduler).
- src/os/ship.c: crea e imprime barcos; calcula el tiempo estimado según canal/velocidad.
- src/os/os_log.c: wrapper de logging del OS; centraliza el formateo y delega en `platform_log`.
- src/platform/esp32/platform_esp32.cpp: implementación ESP32 de `platform_log` y `platform_delay_ms`.
- src/main.cpp: entry point Arduino para ESP32; llama `app_init()` y `app_loop()`.

---

# Algoritmos de calendarización (detalle interno)

Esta sección describe los algoritmos **en términos de nuestra implementación** (no solo la teoría). En particular:

- La lógica de calendarización vive en `src/os/scheduler.c`.
- El scheduler mantiene **dos colas internas**: una para `DIR_LEFT` y otra para `DIR_RIGHT_TO_LEFT`.
- El scheduler NO ejecuta el cambio de contexto; solo decide. El cambio de contexto lo realiza el dispatcher.

## Estructuras internas usadas

### Colas por dirección

- `queue_left` y `queue_right` (tipo `queue_t`).
- Cada cola es circular y tiene capacidad fija `MAX_SHIPS` (en este proyecto: 4 por dirección).
- Si una cola está llena, `scheduler_add()` registra el evento y NO encola el PCB.

### “Peek” vs “Select”

En nuestro diseño hay dos operaciones distintas:

- `scheduler_peek_best()`: devuelve el candidato “mejor” según la política, **sin removerlo** de la cola.
- `scheduler_select_next()`: devuelve el siguiente a ejecutar **y lo remueve** de la cola.

Esto es importante porque:

- La preempción se decide con `scheduler_check_preemption()` usando un `peek`.
- El despacho real se hace con `select_next` cuando el canal está libre (o cuando el dispatcher hace context switch).

### Flujo por tick (cómo se usa en app)

En cada tick, `app_loop()` sigue el patrón:

1) `scheduler_submit()` para tareas cuyo `arrival_time == tick` (release).
2) Si hay un PCB ejecutándose, se consulta `scheduler_check_preemption(running)`.
3) Si el canal está libre, se despacha con `scheduler_select_next()`.
4) Se ejecuta 1 tick de CPU simulada (`canal_update()`).
5) En RR, se consume quantum con `scheduler_tick(running)` y si llega a 0 se pide context switch.

Con esto, el `app` queda desacoplado de los detalles de cada política.

## 1) FIFO / FCFS (SHIP_SCHED_FIFO)

### Objetivo

Atender en orden de llegada (FCFS) sin favorecer permanentemente una dirección.

### Selección (cuando el canal está libre)

- `scheduler_peek_best()` y `scheduler_select_next()` usan internamente `peek_fifo()` / `select_fifo()`.
- Si **solo hay una cola con elementos**, se atiende esa cola (front de la cola).
- Si **ambas colas tienen elementos**, el scheduler alterna usando la variable interna `last_direction`:
   - Si la última atención fue `DIR_LEFT`, ahora se atiende `DIR_RIGHT_TO_LEFT`.
   - En caso contrario, se atiende `DIR_LEFT`.

Este detalle es específico de nuestra implementación: mejora la equidad entre direcciones.

### Preempción

No es preemptivo por política. En nuestro código, `scheduler_check_preemption()` retorna `SCHED_PREEMPT_NONE` para FIFO.

### Complejidad

- O(1) por selección (solo consulta front de colas).

## 2) PRIORITY (SHIP_SCHED_PRIORITY)

### Objetivo

Seleccionar el PCB con mayor prioridad (`pcb->ship.priority`).

### Selección

- `scheduler_peek_best()` usa `peek_best_global(is_better_priority)`.
- `scheduler_select_next()` usa `select_best_global(is_better_priority)`.

En ambos casos se hace:

1) Buscar el “mejor” dentro de cada cola recorriéndola completa (`queue_peek_best_by`).
2) Comparar el mejor de izquierda vs el mejor de derecha.
3) Devolver el mejor global.

Al seleccionar (remover), se elimina el PCB específico con `queue_remove_item()`.

### Preempción

Nuestra condición de preempción es estricta:

- Si existe un listo con `priority` mayor que el `running`, `scheduler_check_preemption()` retorna `SCHED_PREEMPT_PRIORITY`.
- Si es igual o menor, no preempta.

### Complejidad

- Peek: O(n) (recorre colas).
- Select: O(n) para encontrar + O(n) para remover por compactación ⇒ O(n) total (constantes mayores).

## 3) SJF (SHIP_SCHED_SJF)

### Objetivo

Seleccionar el PCB con menor “trabajo” estimado.

### Qué métrica usamos realmente

En esta implementación, SJF usa `pcb->thread.remaining_time` como aproximación del tiempo total de servicio.

### Selección

- Peek: `peek_best_global(is_better_thread.remaining_time)`.
- Select: `select_best_global(is_better_thread.remaining_time)`.

### Preempción

En este proyecto, SJF se trata como **no preemptivo**: `scheduler_check_preemption()` no preempta en política SJF.

### Complejidad

- Igual que PRIORITY: O(n) por búsqueda y O(n) por remoción del elemento seleccionado.

## 4) SRTN (SHIP_SCHED_SRTN)

### Objetivo

Ejecutar siempre el proceso con **menor tiempo restante** (Shortest Remaining Time Next).

### Selección

Cuando el canal está libre, la selección es idéntica a SJF:

- `peek_best_global(is_better_thread.remaining_time)` y `select_best_global(is_better_thread.remaining_time)`.

### Preempción

La diferencia clave está en `scheduler_check_preemption()`:

- Se calcula `best = scheduler_peek_best()`.
- Si `best->thread.remaining_time < running->thread.remaining_time`, el scheduler devuelve `SCHED_PREEMPT_SRTN`.

Detalle importante: la comparación es estricta (`<`). Si son iguales, no preempta.

### Complejidad

- Preempción: el check requiere un `peek` O(n).
- Selección/remoción: O(n).

## 5) EDF (SHIP_SCHED_EDF)

### Objetivo

Ejecutar el proceso cuyo deadline absoluto es el más cercano (Earliest Deadline First).

### Deadline absoluto (implementación)

En nuestra implementación, el deadline que define el usuario es **relativo** (`pcb->thread.deadline`).
Al liberar la tarea con `scheduler_submit(pcb, now_ticks, running)` se fija:

$$D_{abs} = arrival\_time + deadline$$

Esto queda almacenado en `pcb->thread.thread.abs_deadline`.

### Selección

- Peek: `peek_best_global(is_better_thread.abs_deadline)`.
- Select: `select_best_global(is_better_thread.abs_deadline)`.

### Preempción

En `scheduler_check_preemption()`:

- Si existe un listo con `thread.abs_deadline < running->thread.abs_deadline`, retorna `SCHED_PREEMPT_EDF`.

Como en otras políticas, la comparación es estricta (`<`).

### Control de admisión (feasibility) en EDF

Antes de aceptar una tarea nueva, se calcula la utilización total:

$$U = \sum_i \frac{C_i}{T_i}$$

En esta implementación:

- Se calcula en entero escalado (PPM) para evitar `float`.
- Cada término C/T se redondea hacia arriba (conservador) para evitar aceptar tareas marginales que en realidad podrían violar U<=1.
- Se suma la utilización de:
   - El proceso en ejecución (si existe).
   - Todos los procesos en cola izquierda.
   - Todos los procesos en cola derecha.
   - El candidato “extra” que se quiere liberar.
- Si `U > 1`, se rechaza la tarea.

Detalles específicos del código:

- Escala: `EDF_UTIL_SCALE_PPM = 1_000_000`.
- Término: `edf_util_term_ppm(C, T)` calcula `ceil(C*PPM / T)`.
- Total: `edf_total_util_ppm(running, extra)` recorre todas las colas.

Esto significa que el control de admisión tiene costo O(n) por submit.

Parámetros usados:
- $C$ = `wcet_ticks` (o fallback a tiempo del barco si no se define).
- $T$ = `period_ticks` (o fallback a `deadline_ticks` si no se define).

Nota: este test corresponde al caso clásico de EDF con $D=T$ (o aproximación), que es el supuesto que usamos cuando no se define un período explícito.

## 6) Round Robin (SHIP_SCHED_RR)

### Objetivo

Repartir CPU de forma “justa” usando time-slicing (quantum).

### Selección

RR reutiliza el mismo criterio de FIFO para seleccionar el siguiente:

- Peek: `peek_fifo()`
- Select: `select_fifo()`

### Inicialización del quantum

La inicialización del quantum se hace en el **momento de despacho**, no al encolar:

- `dispatcher_dispatch_to_canal()` llama `scheduler_on_dispatch(pcb)`.
- En RR, `scheduler_on_dispatch()` asigna `pcb->thread.quantum = rr_quantum_ticks()`.
- `rr_quantum_ticks()` usa la configuración (`scheduler_config_t`) y cae a default si es inválida.

Este detalle evita bugs de quantum “viejo” cuando un PCB vuelve a READY y luego reingresa.

### Consumo del quantum y preempción

En cada tick:

- `scheduler_tick(running)` decrementa el quantum exactamente una vez.
- Cuando el quantum llega a 0, retorna `SCHED_PREEMPT_RR_QUANTUM`.
- El `app_loop()` interpreta esa razón y llama al dispatcher para el cambio de contexto.

### Complejidad

- Selección FIFO: O(1).
- Tick: O(1).

---

# PCB y Dispatcher: relación con el scheduler

## PCB (Process Control Block)

- Rol: estructura que representa la tarea en el sistema.
- Contiene:
   - Datos del barco (copia local) y estado.
   - Contabilidad de ejecución: `thread.remaining_time`.
   - RR: `quantum`.
   - EDF/RT: `arrival_time`, `deadline`, `thread.abs_deadline`, `wcet_ticks`, `period_ticks`.

## Dispatcher

- Rol: ejecutar el cambio de contexto solicitado.
- Flujo típico:
   1) Remueve el proceso actual del canal (`canal_remove_current`).
   2) Lo re-encola en el scheduler (`scheduler_add`) si aún no terminó.
   3) Selecciona el siguiente (`scheduler_select_next`).
   4) Despacha al canal (`dispatcher_dispatch_to_canal`), que llama `scheduler_on_dispatch` (para quantum RR) y luego `canal_try_enter`.

## Scheduler

- Rol: decidir qué corre y cuándo debe preemptar.
- Interacción:
   - `app_loop` es el que llama a `scheduler_check_preemption` y `scheduler_tick` para saber si debe invocar al dispatcher.
   - El scheduler nunca manipula el canal directamente; solo opera sobre PCBs y colas.

---

# Validación del sistema

El sistema debe poder:

* Ejecutarse en simulación sin hardware
* Ejecutarse en ESP32 con hardware
* Mantener el mismo comportamiento en ambos

---
