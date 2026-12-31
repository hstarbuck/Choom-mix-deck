package com.choom.controller

import java.io.ByteArrayOutputStream
import java.io.IOException
import java.io.InputStream
import java.nio.charset.StandardCharsets
import java.util.Locale

/**
 * Reads exactly one newline-terminated UTF-8 protocol frame.
 * EOF in the middle of a frame is a transport failure, never valid JSON.
 */
internal fun readProtocolFrame(input: InputStream): String? {
    val bytes = ByteArrayOutputStream()
    while (true) {
        val next = input.read()
        if (next < 0) {
            if (bytes.size() == 0) return null
            throw IOException("Laptop closed connection mid-JSON frame (${bytes.size()} bytes received)")
        }
        if (next == 10) {
            var frame = bytes.toByteArray()
            if (frame.isNotEmpty() && frame[frame.lastIndex] == 13.toByte()) {
                frame = frame.copyOf(frame.size - 1)
            }
            if (frame.isEmpty()) {
                bytes.reset()
                continue
            }
            return String(frame, StandardCharsets.UTF_8)
        }
        if (bytes.size() >= 1_048_576) {
            throw IOException("Laptop sent an oversized JSON frame")
        }
        bytes.write(next)
    }
}

/** Safe wire-level details for a malformed complete frame; no PIN or payload fields are logged. */
internal fun describeInvalidProtocolFrame(line: String): String {
    val bytes = line.toByteArray(StandardCharsets.UTF_8)
    val hex = bytes.take(16).joinToString(" ") { "%02X".format(Locale.ROOT, it.toInt() and 0xff) }
    val preview = line.take(32).map { if (it.code in 0x20..0x7e) it else '?' }.joinToString("")
    return "Laptop sent invalid JSON frame (${ '${' }bytes.size} bytes, ${ '${' }line.length} characters; hex=${ '${' }hex; text='${ '${' }preview}')"
}
