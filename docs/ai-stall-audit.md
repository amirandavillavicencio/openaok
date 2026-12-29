# Seguimiento de actividad de IA y recursos inagotables

## Cambios en `total-war-ai`

- El lobby local activa por defecto los recursos inagotables y permite
  desactivarlos. No se añadió una segunda opción: se conserva
  `GameSetup::infinite_resources` y su serialización. El valor por defecto de
  `GameSetup` y de la línea de comandos sigue desactivado.
- Con la opción activa, recolectar conserva la cantidad de la fuente. El
  aldeano todavía recoge hasta su capacidad, camina y deposita normalmente;
  el coste de unidades no cambia. La misma opción evita que se pudran las
  carcasas.
- El freno de cola del centro urbano para avanzar de edad solo se aplica
  cuando la IA puede pagar la edad. Se conserva el umbral de viabilidad 10.
  No se cambiaron indiscriminadamente constantes de los scripts originales.

## Verificación focalizada de fuentes

`AOE_VERIFY_ONLY=inexhaustible` usa fuentes con cuatro unidades y las trabaja
durante 300 segundos simulados. Comprueba oro, piedra, madera, bayas, peces,
granjas y una oveja cazada; exige que una fuente con opción activa permanezca
en cuatro y que al menos doce unidades lleguen al depósito. Compara con la
misma fuente finita, que se agota. También comprueba que entrenar aldeanos
sigue cobrando su precio original.

El escenario se ejecuta con datos locales del usuario. Los recursos
propietarios no se guardan en Git ni se incluyen en el artefacto. La prueba
usa el transporte y depósitos normales, no entrega recursos directamente.

## Partidas IA contra IA

Semilla 424242, Arabia normal, dificultad máxima, dos IA. La población es el
límite configurado por jugador.

| Revisión / configuración | Límite | Tiempo simulado | Observación |
| --- | ---: | ---: | --- |
| Base `total-war`, recursos finitos | 10.000 | 30 min | Ambas IA seguían en Edad Oscura; ejércitos 0 y 24. |
| Base `total-war`, recursos finitos | 10.000 | 60 min | Ambas seguían en Edad Oscura; 143/144 aldeanos, ejércitos 0/29. |
| `total-war-ai`, inagotables | 10.000 | 30 min | Ambas llegaron a Feudal; 65/60 aldeanos y ejércitos 18/80. |
| `total-war-ai`, inagotables | 10.000 | hasta 45 min | Infracción de acceso a memoria `0xC0000005`; justo antes, una IA tenía 76 aldeanos, 214 militares y 10 grupos de ataque. |
| `total-war-ai`, inagotables | 200 | 60 min | Una IA llegó a Imperial, con 61 aldeanos y ejército de 96; la otra fue eliminada. |
| Regicida, inagotables | 10.000 | 30 min | Partida terminó por eliminación; superviviente Feudal, 59 aldeanos y ejército de 105. |
| Combate total, inagotables | 10.000 | 30 min | Partida terminó por eliminación; superviviente Castillo, 52 aldeanos y ejército de 448. |

Regicida, Combate total y Arabia se ejecutaron en el binario Windows CI de
esta rama, con los recursos originales copiados solo al directorio de trabajo.
Los grupos de ataque son una métrica de planificación de ofensiva, no una
medición de daño efectivo.

## Límite pendiente: infracción de memoria

La caída también se reproduce con `infinite_resources` activo, así que no se
explica por el agotamiento de una fuente. Se observó cerca del minuto 45 en
una partida de 10.000. No hay un volcado utilizable ni una traza simbólica en
este entorno; por ello no se atribuye a una causa concreta ni se presenta una
reparación especulativa. Se debe retomar con un volcado de la misma
reproducción antes de tocar combate, eliminación o asignación de memoria.

## Alcance pendiente

- Las partidas prolongadas de 10.000 no quedaron verificadas hasta 60 minutos
  con este binario porque la infracción ocurre antes.
- La prueba de recursos cubre una oveja cazada; ciervos y jabalíes no se usan
  como casos independientes del mismo escenario de recolección.
- Los resultados de 30 y 60 minutos describen actividad observada y no
  demuestran que cada IA pueda sostener la guerra indefinidamente.
