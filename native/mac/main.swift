import Foundation
import CoreMediaIO
import CoreMedia
import CoreVideo

let duration = CMTime(value: 1, timescale: 30)
let work = DispatchQueue(label: "com.geecrumb.veylumacam.frames")

func format() -> CMIOExtensionStreamFormat {
    var desc: CMVideoFormatDescription?
    precondition(CMVideoFormatDescriptionCreate(allocator: kCFAllocatorDefault,
        codecType: kCVPixelFormatType_32BGRA, width: 1280, height: 720,
        extensions: nil, formatDescriptionOut: &desc) == noErr)
    return CMIOExtensionStreamFormat(formatDescription: desc!,
        maxFrameDuration: duration, minFrameDuration: duration, validFrameDurations: nil)
}

final class Endpoint: NSObject, CMIOExtensionStreamSource {
    let formats = [format()]
    var stream: CMIOExtensionStream!
    var target: CMIOExtensionStream?
    var sender: CMIOExtensionClient?
    var timer: DispatchSourceTimer?
    var busy = false
    let input: Bool
    init(input: Bool) {
        self.input = input
        super.init()
        stream = CMIOExtensionStream(localizedName: input ? "VeylumaCam Input" : "VeylumaCam",
            streamID: UUID(uuidString: input ? "83FD68F6-246A-4E9B-8BAA-BD4EA435F229" :
                "CC695302-26D4-45E5-84BE-A7843B35F790")!,
            direction: input ? .sink : .source, clockType: .hostTime, source: self)
    }
    var availableProperties: Set<CMIOExtensionProperty> {
        var result: Set<CMIOExtensionProperty> = [.streamActiveFormatIndex, .streamFrameDuration]
        if input { result.formUnion([.streamSinkBufferQueueSize,.streamSinkBuffersRequiredForStartup]) }
        return result
    }
    func streamProperties(forProperties properties: Set<CMIOExtensionProperty>) throws -> CMIOExtensionStreamProperties {
        let p = CMIOExtensionStreamProperties(dictionary: [:])
        p.activeFormatIndex = 0
        p.frameDuration = duration
        if input {
            p.sinkBufferQueueSize = 3
            p.sinkBuffersRequiredForStartup = 1
        }
        return p
    }
    func setStreamProperties(_ properties: CMIOExtensionStreamProperties) throws {}
    func authorizedToStartStream(for client: CMIOExtensionClient) -> Bool {
        guard input else { return true }
        guard sender == nil || sender === client else { return false }
        sender = client
        return true
    }
    func startStream() throws {
        guard input, timer == nil else { return }
        let t = DispatchSource.makeTimerSource(queue: work)
        timer = t
        t.schedule(deadline: .now(), repeating: .nanoseconds(33333333))
        t.setEventHandler { [weak self] in self?.pump() }
        t.resume()
    }
    func pump() {
        guard !busy, let client = sender else { return }
        busy = true
        stream.consumeSampleBuffer(from: client) { sample, seq, flags, _, _ in
            work.async {
                self.busy = false
                guard let buffer = sample, self.sender === client else { return }
                let now = DispatchTime.now().uptimeNanoseconds
                self.target?.send(buffer, discontinuity: flags, hostTimeInNanoseconds: now)
                self.stream.notifyScheduledOutputChanged(CMIOExtensionScheduledOutput(
                    sequenceNumber: seq, hostTimeInNanoseconds: now))
            }
        }
    }
    func stopStream() throws {
        timer?.cancel()
        timer = nil
        sender = nil
        busy = false
    }
}

final class Device: NSObject, CMIOExtensionDeviceSource {
    var device: CMIOExtensionDevice!
    let source = Endpoint(input: false)
    let sink = Endpoint(input: true)
    override init() {
        super.init()
        device = CMIOExtensionDevice(localizedName: "VeylumaCam",
            deviceID: UUID(uuidString: "8228592B-BF29-4F29-A7DA-0FE1055E8401")!,
            legacyDeviceID: nil, source: self)
        sink.target = source.stream
        try! device.addStream(source.stream)
        try! device.addStream(sink.stream)
    }
    var availableProperties: Set<CMIOExtensionProperty> { [.deviceTransportType,.deviceModel] }
    func deviceProperties(forProperties properties: Set<CMIOExtensionProperty>) throws -> CMIOExtensionDeviceProperties {
        let p = CMIOExtensionDeviceProperties(dictionary: [:])
        p.transportType = 0x76697274
        p.model = "VeylumaCam"
        return p
    }
    func setDeviceProperties(_ properties: CMIOExtensionDeviceProperties) throws {}
}

final class Provider: NSObject, CMIOExtensionProviderSource {
    var provider: CMIOExtensionProvider!
    let camera = Device()
    override init() {
        super.init()
        provider = CMIOExtensionProvider(source: self, clientQueue: work)
        try! provider.addDevice(camera.device)
    }
    func connect(to client: CMIOExtensionClient) throws {}
    func disconnect(from client: CMIOExtensionClient) {
        if camera.sink.sender === client { try? camera.sink.stopStream() }
    }
    var availableProperties: Set<CMIOExtensionProperty> { [.providerManufacturer] }
    func providerProperties(forProperties properties: Set<CMIOExtensionProperty>) throws -> CMIOExtensionProviderProperties {
        let p = CMIOExtensionProviderProperties(dictionary: [:])
        p.manufacturer = "VeylumaCam"
        return p
    }
    func setProviderProperties(_ properties: CMIOExtensionProviderProperties) throws {}
}
let service = Provider()
CMIOExtensionProvider.startService(provider: service.provider)
dispatchMain()
