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
│   │   ├── app.c
│   │   └── app.h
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

La lógica principal no debe tocarse para cambiar estos valores.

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

## Resultado esperado

```
App init
App loop ejecutando...
App loop ejecutando...
...
```

---

# Validación del sistema

El sistema debe poder:

* Ejecutarse en simulación sin hardware
* Ejecutarse en ESP32 con hardware
* Mantener el mismo comportamiento en ambos

---
