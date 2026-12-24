## FT150TS Dashboard v3.13.0

Estilos nuevos, CarPlay al día con DiPlay 0.2.22 y la app lista para el firmware v1.9 de la tarjeta.

### Estilos nuevos (Ajustes > Apariencia, salen primero en la lista)
- **Panel MAX:** el look de tu MAX Pantalla. Tarjetas casi negras, mosaicos con degradado en diagonal y el cian de la casa.
- **Líquido:** el vidrio de iOS 26, el mismo material del CarPlay nuevo. Así la pestaña Auto y el resto de la app combinan. Tiene filo de luz en la esquina, reflejo abajo y un fondo con cáusticas.
- **Expresivo:** Material 3 Expressive. Contenedores con tinte, esquinas muy redondas y formas de "galleta" grandes.
- **Terminal:** verde fósforo sobre negro puro, con rejilla de puntos, corchete de esquina y cursor de bloque.
- **Bauhaus:** amarillo, rojo y azul con sombras sólidas y geometría.
- **Cabina:** HUD de aviónica en ámbar, con corchetes en las esquinas, escala y retícula.
- La **Mezcla** también usa los adornos y fondos nuevos, así que hay muchas más combinaciones.

### CarPlay (DiPlay)
- En el diálogo de CarPlay, FT150TS revisa si hay un DiPlay más nuevo en GitHub (cada 12 h como mucho) y te dice si estás al día.
- DiPlay 0.2.22 viene firmado con el mismo certificado. Se instala encima y conservas el emparejamiento con el iPhone. El servicio del mapa no cambió, así que la pestaña Auto sigue funcionando igual.
- Tip para el modo Ventana: DiPlay 0.2.22 trae "Keep CarPlay in launcher card" (experimental), que deja CarPlay dentro de la ventana de DiPlay.

### Tarjeta (firmware v1.9)
- En Moto > Casa y Telegram ahora sale **quién lee el bot**: la S3 del cuarto (ESP32 Home) o la tarjeta directo. También sale cuántos **avisos de estado mandó la moto a la casa** por ESP-NOW.
- Con firmware v1.8 o más viejo, estos renglones no aparecen y todo lo demás sigue igual.
