# SOFI Win3x: auditoría de aislamiento y persistencia

**Base auditada:** rama `experiment/sofi-win3x-900-first4`, build #903, commit base `435f3a3`.  
**Alcance:** inspección de solo lectura de la arquitectura ImGui, renderizado, entrada, escalado, fuentes y persistencia.  
**Estado:** auditoría documentada; no constituye autorización para modificar componentes fuera del alcance Win3x.

## 1. Restricciones innegociables

- El trabajo se limita a la interfaz ImGui/SOFI Win3x.
- No modificar DOSBox/core, lógica del emulador, ZillaLib, Commander ni la UI Pure.
- No alterar las skins None, Neon Blue ni Neon Blue ENG. La referencia visual y funcional es #873.
- No cambiar Rajdhani ni el atlas, las preferencias o el comportamiento de las skins originales.
- Win3x debe conservar su estado al cambiar de skin y al cerrar/reabrir SOFI.
- FUENTES solo admite TTF. No usar ni admitir FON o `system.fon`.
- Las familias TTF acordadas son IBM Plex Sans, Work Sans y VT323.

## 2. Arquitectura ImGui observada

- La aplicación crea un contexto ImGui mediante `ImGui::CreateContext()`.
- El flujo principal utiliza una única secuencia `NewFrame()`, dibujo, `Render()` y `ImGui_ImplOpenGL3_RenderDrawData()` por fotograma.
- La UI ImGui se ejecuta desde `AfterFrame()` cuando ImGui está listo, la textura OSD existe y el OSD está visible.
- El backend OpenGL3 se inicializa con `#version 130`.
- El INI ImGui actual apunta a `SofiCommanderIniPath`, compartido.
- El cambio de skin no destruye ni recrea el contexto ImGui; cierra ventanas de skin, guarda/cambia fondos y actualiza la selección.
- Los eventos de ratón, rueda, teclado y foco escriben en el `ImGuiIO` del contexto actual.
- `SofiUpdateUIScaling()` actualiza escala, tamaño lógico, framebuffer y offsets; Win3x aplica además `SofiWin3xZoom`.
- El parche `tools/patch_imgui_opengl3_scaling.py` mantiene offsets de viewport/scissor en variables estáticas globales del backend. Esto debe revisarse antes de usar varios contextos.

## 3. Textura OSD y composición

- `srfOSD` se crea como superficie de 960×540.
- `DBPS_SubmitOSDFrame()` actualiza sus píxeles BGRA mediante `SetPixelsBGRA()`.
- El OSD se dibuja en pantalla utilizando esa superficie.
- Commander muestra la misma textura mediante `ImGui::Image()`; no dispone de una copia independiente.
- La textura es un recurso compartido entre el OSD y Commander. No debe confundirse con un render target ImGui exclusivo.
- No se ha identificado una necesidad de duplicar `srfOSD` para aislar tipografía o estado de Win3x.

## 4. Fuentes

- `SofiLoadNavigationFont()` carga `Rajdhani-SemiBold.ttf` en el atlas del contexto ImGui actual.
- La carga observada utiliza `ImGui::GetIO().Fonts->AddFontFromFileTTF(...)`.
- En el `main.cpp` inspeccionado no se encontraron referencias a `system.fon` ni a archivos `.fon`.
- No se encontraron usos de `PushFont`, `FontDefault`, `FontGlobalScale` o `ScaleAllSizes` en ese archivo.
- Dear ImGui v1.91.9b permite crear un contexto con atlas propio si no se suministra un atlas compartido.
- La contaminación tipográfica reportada por el usuario demuestra que aislar únicamente las preferencias no basta: atlas, carga y selección de fuentes deben quedar confinados a Win3x.

## 5. Persistencia Win3x observada

Claves persistentes identificadas en `main.cpp`:

- Zoom: `sofi_win3x_zoom`.
- Program Manager: `win3x_pm_x`, `win3x_pm_y`, `win3x_pm_width`, `win3x_pm_height`, `win3x_pm_maximized`.
- Iconos MAIN: `win3x_main_icon_<i>_x`, `win3x_main_icon_<i>_y`.

No se identificaron claves equivalentes para la geometría de las ventanas VIDEO, AUDIO, CORE, OSD, INPUT ni para los grupos.

Hay estado Win3x repartido en variables globales y estáticas, entre ellas:

- `SofiWin3xGroupOpen[3]`, `SofiWin3xGroupMinimized[3]`, `SofiWin3xGroupMaximized[3]`.
- Posiciones y tamaños de restauración de ventanas CORE, VIDEO y otras.
- Variables locales estáticas del Program Manager para minimización, maximización, geometría y posición/tamaño restaurados.
- Varias ventanas custom utilizan `ImGuiWindowFlags_NoSavedSettings` y gestionan geometría manualmente; un INI independiente no bastará para persistirlas.

`SofiCloseSkinWindows()` reinicia estados de apertura/minimización/maximización y otros flags de ventanas. Debe revisarse su interacción con el cambio de skin para evitar perder la sesión Win3x.

## 6. Matriz de dependencias

| Área | Tratamiento |
|---|---|
| Atlas y fuentes Win3x | Exclusivos de Win3x |
| Preferencias tipográficas y apariencia | Exclusivas y persistentes |
| Geometría, ventanas, grupos e iconos Win3x | Sesión propia y persistente |
| Contexto ImGui original | Conservar sin cambios para las skins existentes |
| Contexto Win3x | Independiente, sujeto a diseño y validación |
| Ratón, teclado y foco | Servicios compartidos con enrutamiento explícito al contexto activo |
| Escalado y zoom | Estado propio por skin; evitar contaminación de coordenadas |
| Viewport/scissor OpenGL | Adaptar si se introducen contextos múltiples; hoy hay offsets estáticos globales |
| `srfOSD` | Recurso compartido; no duplicar sin necesidad demostrada |
| DOSBox/core, ZillaLib, Pure UI, Commander | Fuera de alcance |

## 7. Riesgos técnicos que deben resolverse

1. Un segundo contexto ImGui exige enrutar todos los eventos al contexto activo y gestionar correctamente foco, captura y liberación de botones.
2. Los offsets de viewport/scissor del parche OpenGL3 no son actualmente estado por contexto.
3. El zoom Win3x y la transformación de coordenadas deben mantenerse coherentes con el contexto activo.
4. El estado Win3x está distribuido; cambiar de skin no debe destruirlo ni reiniciarlo.
5. Las ventanas con `NoSavedSettings` necesitan persistencia explícita de geometría y estado.
6. La textura OSD compartida debe seguir componiéndose en el orden actual y Commander debe conservar su funcionamiento.

## 8. Arquitectura objetivo propuesta

- Mantener el contexto ImGui actual como contexto de las skins originales.
- Crear un contexto Win3x con atlas propio, activado únicamente cuando Win3x sea la skin seleccionada.
- Ejecutar una sola pasada ImGui activa por fotograma.
- Mantener OSD y servicios de emulación compartidos, sin cambiar su implementación.
- Enrutar entrada, foco, escalado y offsets de render al contexto activo.
- Centralizar el estado persistente de Win3x en una estructura de sesión propia (conceptualmente `SofiWin3xSession`).
- Guardar y restaurar de forma explícita la geometría de las ventanas custom, estados de grupos, Program Manager, iconos, zoom y preferencias Win3x.
- Mantener el almacenamiento Win3x separado del INI/configuración tipográfica de las skins originales.

## 9. Orden de implementación acordado

1. **Primera etapa autorizada:** centralizar la sesión Win3x y su persistencia, sin modificar apariencia, fuentes, contexto ImGui, backend, DOSBox, ZillaLib ni skins originales.
2. Revisar y validar la primera etapa antes de continuar.
3. Separar el contexto ImGui y validar la selección de contexto.
4. Resolver entrada, foco, escalado, viewport/scissor y composición.
5. Implementar el administrador TTF exclusivo.
6. Ejecutar pruebas de persistencia y regresión contra #873.

## 10. Pruebas de aceptación

- Win3x recupera su sesión tras cambiar a otra skin y volver.
- Win3x recupera su sesión después de cerrar y reiniciar SOFI.
- Posiciones, tamaños, estados de ventanas, grupos, iconos y zoom se restauran correctamente.
- Ninguna preferencia de Win3x modifica las skins originales.
- None, Neon Blue y Neon Blue ENG permanecen equivalentes a la referencia #873.
- Commander, OSD y la entrada continúan funcionando.
- No hay cambios en DOSBox/core, ZillaLib ni Pure UI.

---

**Nota de rigor:** esta auditoría registra el comportamiento observado en la base indicada y las decisiones de arquitectura propuestas. Los puntos marcados como riesgos o arquitectura objetivo no deben interpretarse como funcionalidades ya implementadas o verificadas.
