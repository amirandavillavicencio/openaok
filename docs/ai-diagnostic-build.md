# Resultado del primer hito de diagnóstico de IA

Fuente: `total-war` en `40a45f767964a09959da5625f218afaf7450efca`.
Commit de código compilado: `6afc89d261e5cb22122325813fd5bb4355320783`.
Run: https://github.com/amirandavillavicencio/openaok/actions/runs/52541257903

El job Windows terminó **success**. Pasó el control de coma flotante de la
simulación, compiló el ejecutable y el conversor y comprobó sus secciones PE.
No se ejecutó una partida, una simulación de IA, el test de determinismo ni
ninguna prueba de 30/60/120 minutos. La compilación no confirma reparación.

Artefacto:
https://github.com/amirandavillavicencio/openaok/actions/runs/52541257903/artifacts/18154930132

SHA-256 del ZIP exterior de GitHub Actions:

```text
e16d8c3afb7e9de83314348dc66d73e00280f5f28747809ee2aceac074e26dce
```

SHA-256 de `build/OpenAoK.exe`:

```text
480a5dba48ccb9e0bc389011aaa6cd3c4670a384b8dd2ada1e1c3ab873a690b0
```

El ZIP interior tiene un SHA-256 distinto, contenido en `ZIP-SHA256SUMS.txt`
dentro del artefacto. Estos hashes proceden de Actions; no se verificaron
localmente byte a byte.

El usuario creó un workspace independiente para IA y autorizó copiar datos
originales de una fuente privada, manteniendo esa fuente en modo lectura.
Esta sesión no tiene permiso de escritura en el nuevo workspace. La creación
inicial recibió acceso denegado; no se repitió ni se solicitó elevación. No
se copió ningún recurso ni se probó ninguna instalación jugable.

Continuación desde una sesión iniciada en el nuevo workspace de IA:

1. Consultar `total-war-ai` y materializar el commit de diagnóstico allí.
2. Copiar solo los recursos legales necesarios desde la fuente que el usuario
   indicó en la conversación. Mantener la ruta privada fuera del repositorio.
   Dejar el origen intacto y los recursos copiados fuera de Git.
3. Ejecutar IA contra IA con semilla y ajustes fijos, registrar
   `AOE_AI_DIAG=1` a 200 y 10.000 de población y comparar con `total-war`.
4. Seguir la primera discrepancia con métricas de órdenes, navegación y CPU;
   reproducir el bloqueo con igual semilla antes de modificar estrategia.
5. Corregir una causa confirmada a la vez y probar de nuevo. Las campañas
   30/60/120 minutos corresponden al hito posterior a la corrección.

Ninguna causa del estancamiento está confirmada todavía. No hay comparación
cuantitativa de partidas ni resultados prolongados que reportar. No se creó
ni instaló una versión jugable nueva.
