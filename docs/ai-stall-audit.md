# Auditoría inicial de estancamiento de IA

Base: rama remota `total-war`, commit `40a45f767964a09959da5625f218afaf7450efca`.
Este hito agrega observación, sin cambios de estrategia ni nuevas ventajas a la IA.

## Estado de reproducción

Aún no se ha reproducido el estancamiento con una partida nueva de esta rama.
GitHub Actions compila sin datos propietarios; el checkout institucional impidió
crear `%USERPROFILE%\\Downloads\\OpenAoK-AI-Dev` (acceso denegado). No se
intentó elevación ni un segundo comando de creación. No se ha tocado el entorno
de expansión ni ninguna instalación jugable. No hay un paquete privado de datos
en el entorno independiente. Por tanto **ninguna causa del estancamiento está
confirmada** y no corresponde cambiar todavía la planificación económica/militar.

## Riesgos observados en el código, pendientes de probar

- `Brain.cpp` ejecuta una pasada aproximadamente cada 1000 ms simulados por IA,
  escalonada 125 ms por asiento. Si una pasada supera su presupuesto de CPU,
  una velocidad acelerada puede agravar el retraso real. No hay medida de CPU aún.
- La corrección previa deja `five-percent-pop` fuera de las constantes escaladas.
  `pop-cap`, `unit-max`, `deathmatch-unit-max`, 10, 15, 20 y 30 por ciento
  sí escalan de 200 a 10.000. Cada uso debe revisarse con las reglas reales.
- `Executor::ScaleTotalWar` calcula aldeanos objetivo como
  `clamp(pop_limit/5, 80, 350)`: pide 80 desde el comienzo en límites
  mayores que 200 y nunca más de 350, incluso con capacidad de 10.000.
  El número puede presionar la comida o limitar la economía avanzada. Es una
  hipótesis, no una causa demostrada.
- El objetivo de centros urbanos es `clamp(pop_limit/400, 3, 10)` y el de
  cada tipo de edificio militar `clamp(pop_limit/200, 3, 18)`. Puede crear
  prioridades tempranas y topes tardíos. Hay que medir colocación, recursos y
  colas antes de modificarlos.
- `ScaleTotalWar` vuelve inmediatamente si no hay centro urbano. La lógica
  normal de scripts y economía aún corre; falta verificar si reconstruye uno.
- `Executor::Train/Research/Build` devuelven false por recursos, cupo,
  disponibilidad, cola/edificio o construcción fallida. Sin métricas de rechazo
  no es posible atribuir una pausa a una causa concreta.

## Instrumentación agregada

Con `AOE_AI_DIAG=1`, `Brain.cpp` escribe una línea `[AI-DIAG]` por IA
cada minuto simulado, a stderr. Incluye tiempo, asiento, edad, población/cupo,
aldeanos y militares activos/inactivos, recolectores por recurso, constructores,
reservas, edificios terminados/en obra/ocupados, grupos de ataque, reglas
activadas en la pasada y estado de rendición. Se toma después de las decisiones
y no alimenta la IA ni usa su generador aleatorio. Sin la variable, la
simulación usa el camino anterior. El registro no mide todavía órdenes
completadas, tasa de recolección, fallos de navegación, CPU ni causa de
rechazo; esos campos requieren una segunda instrumentación focalizada.

## Protocolo de reproducción

1. Obtener acceso autorizado a `OpenAoK-AI-Dev` y copiar a él los datos
   originales en modo lectura desde una fuente expresamente identificada.
   No ejecutar pruebas en carpetas jugables.
2. Compilar la rama `total-war-ai` o usar su artefacto Windows en esa copia.
   Registrar hashes del ejecutable y datos de entrada.
3. Con la misma semilla/configuración, comparar la base `total-war` y esta
   instrumentación; empezar con IA contra IA 200 y 10.000 en un mapa normal,
   luego Massive, Regicida y Combate total. Capturar al menos 30 minutos
   simulados si los recursos y el tiempo de CPU lo permiten.
4. Marcar estancamiento solo con jugador vivo, recursos/espacio disponibles y
   ausencia persistente de producción, construcción, investigación, recolección
   y ofensiva. Registrar pérdidas, rendición y victoria por separado.
5. Seguir el primer minuto donde caiga la actividad, habilitar trazas de
   reglas/órdenes y reproducir el bloqueo exacto con la misma semilla. Solo
   entonces implementar una corrección y comparar 30/60/120 minutos.

Este hito no afirma reparación de la IA ni resultados de partidas prolongadas.
