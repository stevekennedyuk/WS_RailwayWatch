package railway.watch

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.time.Instant
import java.time.ZoneId
import java.util.UUID

/** Write with WRITE_TYPE_DEFAULT and await status ACK for each packet. */
object WatchProtocol {
    val service: UUID = UUID.fromString("f9ba1000-8c7d-4f7e-9a31-2ba9d5016900")
    val command: UUID = UUID.fromString("f9ba1001-8c7d-4f7e-9a31-2ba9d5016900")
    val status: UUID = UUID.fromString("f9ba1002-8c7d-4f7e-9a31-2ba9d5016900")

    fun setTime(time: Instant = Instant.now(), zone: ZoneId = ZoneId.systemDefault()): ByteArray {
        require(time.epochSecond in 946684800L..4102444799L)
        val offset = zone.rules.getOffset(time).totalSeconds / 60
        require(offset in -720..840)
        return ByteBuffer.allocate(7).order(ByteOrder.LITTLE_ENDIAN)
            .put(1.toByte()).putInt(time.epochSecond.toInt()).putShort(offset.toShort()).array()
    }
    private fun idPacket(op: Int, id: Long): ByteArray {
        require(id in 1..0xffffffffL)
        return ByteBuffer.allocate(5).order(ByteOrder.LITTLE_ENDIAN).put(op.toByte()).putInt(id.toInt()).array()
    }
    fun notification(id: Long, text: String): List<ByteArray> {
        require(text.isNotEmpty())
        val ascii = text.codePoints().limit(120).toArray().map { if (it in 32..126) it.toByte() else 63.toByte() }
        return ascii.chunked(15).mapIndexed { index, chunk ->
            idPacket(if (index == 0) 0x10 else 0x11, id) + chunk.toByteArray()
        } + listOf(idPacket(0x12, id))
    }
    fun dismiss(id: Long): ByteArray = idPacket(0x13, id)
    fun secondsHand(visible: Boolean): ByteArray = byteArrayOf(3, if (visible) 1 else 0)
}
