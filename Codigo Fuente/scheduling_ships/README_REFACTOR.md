# Refactor Plan: Scheduling Ships Project

Este documento describe los cambios necesarios para alinear la implementación actual con los requerimientos funcionales y de arquitectura del sistema de simulación de barcos.

## Cambios a Realizar

### Pasos Iniciales


.

1. **Cada barco como vTask y Creación del barco**
    - El primer paso del refactor es definir y crear la entidad barco (estructura y lógica base).
   - Refactorizar la implementación para que cada barco sea representado por un hilo (vTask) independiente.

2. **Ingreso del barco al sistema**
- Debe existir un mecanismo para añadir el barco a la simulación: puede ser agregándolo a la queue, calendarizándolo directamente, o permitiendo que el calendarizador lo inserte en la queue o canal según corresponda. Se debe definir la forma más adecuada para la arquitectura del sistema

3. **Control de ejecución de barcos (wake/sleep)**
   - El calendarizador debe decidir cuándo cada barco (vTask) se "despierta" (wake) o "duerme" (sleep), simulando el control de CPU, ya que no se puede manipular el calendarizador del sistema operativo subyacente.

4. **Avance de barcos**
   - Cada hilo/barco debe ejecutar la lógica para avanzar su posición en el canal de forma autónoma.

5. **Gestión de velocidades y deadlocks**
   - Implementar lógica para manejar barcos de diferentes velocidades. Si un barco rápido alcanza a uno lento, debe detectarse la colisión (deadlock) y gestionarse adecuadamente.

6. **Semáforo para matriz de estados**
   - Crear un semáforo que proteja el acceso concurrente a la matriz de estados de los barcos, incluyendo las colas y el canal, para evitar condiciones de carrera.

7. **Hilo para LEDs y OLED**
   - Implementar un hilo dedicado (fuera del calendarizador de barcos) para actualizar el estado de los LEDs y la pantalla OLED.

8. **Manejo de interrupciones**
   - Dejar preparado el sistema para manejar interrupciones instantáneas (to-do para implementar en el futuro).

9. **Patrullas como sistema Real Time**
   - Las patrullas deben ser gestionadas como tareas de tiempo real, con prioridad y comportamiento acorde.

## Estado Actual vs. Requerido

- **Actual:**
  - Implementación monolítica o con hilos no completamente independientes para cada barco.
  - Falta de control explícito de wake/sleep por parte del calendarizador.
  - Acceso concurrente a estructuras compartidas sin protección adecuada.
  - Lógica de visualización y lógica de simulación mezcladas o no desacopladas.
  - Sin soporte para interrupciones instantáneas.
  - Patrullas no diferenciadas como tareas de tiempo real.

- **Requerido:**
  - Arquitectura basada en vTasks para cada barco.
  - Calendarizador con control explícito de ejecución de barcos.
  - Sincronización robusta con semáforos.
  - Separación clara entre lógica de simulación y visualización.
  - Infraestructura preparada para interrupciones.
  - Patrullas gestionadas como tareas de tiempo real.

---

Este README debe ser actualizado conforme se avance en el refactor y se implementen los puntos mencionados.