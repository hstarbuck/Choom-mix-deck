package com.choom.controller

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.fail
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.IOException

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
