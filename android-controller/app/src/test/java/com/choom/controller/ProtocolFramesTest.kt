package com.choom.controller

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.fail
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.IOException
import java.io.BufferedInputStream
import java.net.ServerSocket
import java.net.Socket
import java.util.concurrent.atomic.AtomicReference

class ProtocolFramesTest {
    @Test fun readsCompleteFrameAndStripsCarriageReturn() {
        assertEquals("{\"type\":\"paired\"}", readProtocolFrame(ByteArrayInputStream("{\"type\":\"paired\"}\r\n".toByteArray())))
    }

    @Test fun returnsNullOnlyForCleanEof() {
        assertNull(readProtocolFrame(ByteArrayInputStream(ByteArray(0))))
    }

    @Test fun rejectsPartialFrameAtEof() {
        try {
            readProtocolFrame(ByteArrayInputStream("{".toByteArray()))
            fail("A truncated frame must not be accepted")
        } catch (e: IOException) {
            assertEquals("Laptop closed connection mid-JSON frame (1 bytes received)", e.message)
        }
    }

    @Test fun readsPairingAndStateFramesOverFragmentedLoopbackTcp() {
        val frames = listOf(
            "{\"type\":\"pair_required\",\"protocol\":1}",
            "{\"type\":\"paired\",\"protocol\":1}",
            "{\"type\":\"state\",\"params\":{\"master.gain\":0.9},\"decks\":[{},{}]}"
        )
        val server = ServerSocket(0)
        val writerFailure = AtomicReference<Throwable?>(null)
        val writer = Thread {
            try {
                server.accept().use { peer ->
                    val output = peer.getOutputStream()
                    for (frame in frames) {
                        for (byte in (frame + "\\n").toByteArray(Charsets.UTF_8)) {
                            output.write(byte.toInt())
                            output.flush()
                        }
                    }
                }
            } catch (failure: Throwable) {
                writerFailure.set(failure)
            } finally {
                server.close()
            }
        }
        writer.start()

        Socket("127.0.0.1", server.localPort).use { client ->
            val input = BufferedInputStream(client.getInputStream())
            for (frame in frames) assertEquals(frame, readProtocolFrame(input))
            assertNull(readProtocolFrame(input))
        }

        writer.join(3000)
        assertEquals(false, writer.isAlive)
        assertNull(writerFailure.get())
    }

    @Test fun reportsExactBytesForMalformedCompleteFrame() {
        assertEquals(
            "Laptop sent invalid JSON frame (1 bytes, 1 characters; hex=7B; text='{')",
            describeInvalidProtocolFrame("{")
        )
    }

    @Test fun skipsEmptyLinesAndReadsNextFrame() {
        assertEquals(" ok ", readProtocolFrame(ByteArrayInputStream("\n ok \n".toByteArray())))
    }
}
