package com.xof.ft150ts

import android.os.SystemClock
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.withContext
import org.json.JSONArray

/**
 * ¿Hay un DiPlay más nuevo? (v3.13) Revisa los releases oficiales de github.com/shihabal3amri/DiPlay (todos salen como
 * "pre-release") y lo compara con el que tienes. FT150TS NO instala DiPlay: lo actualizas desde DiPlay → About, que
 * verifica el SHA-256 publicado, o bajando el APK del release. Así la confianza en la firma sigue en un solo lugar
 * (CarPlay.FIRMAS_OFICIALES) y nada cambia en el protocolo que usa la pestaña Auto.
 *
 * Revisado el 2026-12-04: 0.2.22 (28 oct 2026) está firmado con el mismo certificado que la 0.2.16–0.2.21, así que se
 * instala encima sin perder el emparejamiento con el iPhone, y su servicio del mapa (EMBED_MAP) no cambió.
 */
object DiPlayNovedades {
    private const val API = "https://api.github.com/repos/shihabal3amri/DiPlay/releases?per_page=10"
    private const val CADA_MS = 12 * 60 * 60 * 1000L

    /** Versión más nueva publicada (ej. "v0.2.22") o null si no se ha revisado / no hay red. */
    val ultima = MutableStateFlow<String?>(null)
    @Volatile private var revisadoEn = -CADA_MS

    /** Revisa GitHub (como mucho cada 12 h). Nunca lanza: sin red se queda como estaba. */
    suspend fun revisar(forzar: Boolean = false) {
        val ahora = SystemClock.elapsedRealtime()
        if (!forzar && ahora - revisadoEn < CADA_MS && ultima.value != null) return
        val v = withContext(Dispatchers.IO) {
            runCatching { LogicaDiPlay.ultimaVersion(Actualizador.leerTexto(API)) }.getOrNull()
        } ?: return
        revisadoEn = ahora
        ultima.value = v
    }
}

/** Parte pura (se prueba en LogicaCarPlayTest). */
object LogicaDiPlay {
    /** De la lista de releases de GitHub, la etiqueta más nueva que traiga un .apk (se aceptan pre-releases). */
    fun ultimaVersion(json: String): String? {
        val l = JSONArray(json)
        var mejor: String? = null
        for (i in 0 until l.length()) {
            val o = l.optJSONObject(i) ?: continue
            if (o.optBoolean("draft")) continue
            val tag = o.optString("tag_name")
            if (ReglasActualizacion.numeros(tag) == null) continue
            val assets = o.optJSONArray("assets") ?: continue
            val conApk = (0 until assets.length()).any { assets.optJSONObject(it)?.optString("name")?.endsWith(".apk", true) == true }
            if (!conApk) continue
            if (mejor == null || ReglasActualizacion.comparar(tag, mejor) > 0) mejor = tag
        }
        return mejor
    }

    /** true si [publicada] ("v0.2.22") es más nueva que la instalada ("0.2.16"). Versión desconocida → false. */
    fun hayNueva(publicada: String?, instalada: String): Boolean =
        publicada != null && instalada.isNotBlank() && ReglasActualizacion.numeros(instalada) != null &&
            ReglasActualizacion.esMasNueva(publicada, instalada)
}
