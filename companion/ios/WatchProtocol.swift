import Foundation

/// Packet builders for a CoreBluetooth central. Write to command UUID with
/// .withResponse, then await a successful status ACK before the next packet.
enum WatchProtocol {
    static let service = UUID(uuidString: "f9ba1000-8c7d-4f7e-9a31-2ba9d5016900")!
    static let command = UUID(uuidString: "f9ba1001-8c7d-4f7e-9a31-2ba9d5016900")!
    static let status = UUID(uuidString: "f9ba1002-8c7d-4f7e-9a31-2ba9d5016900")!

    private static func bytes(_ value: UInt32) -> [UInt8] {
        (0..<4).map { UInt8(truncatingIfNeeded: value >> ($0 * 8)) }
    }
    static func setTime(_ date: Date = Date(), zone: TimeZone = .current) -> Data {
        let seconds = date.timeIntervalSince1970
        precondition(seconds >= 946684800 && seconds <= 4102444799)
        let offset = zone.secondsFromGMT(for: date) / 60
        precondition((-720...840).contains(offset))
        let bits = UInt16(bitPattern: Int16(offset))
        return Data([1] + bytes(UInt32(seconds)) + [UInt8(truncatingIfNeeded: bits), UInt8(bits >> 8)])
    }
    static func notification(id: UInt32, text: String) -> [Data] {
        precondition(id != 0 && !text.isEmpty)
        let ascii = Array(text.unicodeScalars.prefix(120)).map { scalar -> UInt8 in
            (32...126).contains(scalar.value) ? UInt8(scalar.value) : 63
        }
        var packets: [Data] = []
        for offset in stride(from: 0, to: ascii.count, by: 15) {
            packets.append(Data([offset == 0 ? 0x10 : 0x11] + bytes(id) + ascii[offset..<min(offset + 15, ascii.count)]))
        }
        packets.append(Data([0x12] + bytes(id)))
        return packets
    }
    static func dismiss(id: UInt32) -> Data { precondition(id != 0); return Data([0x13] + bytes(id)) }
    static func secondsHand(visible: Bool) -> Data { Data([3, visible ? 1 : 0]) }
}
