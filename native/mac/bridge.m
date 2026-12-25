#import <Foundation/Foundation.h>
#import <CoreMediaIO/CoreMediaIO.h>
#import <SystemExtensions/SystemExtensions.h>

@interface Activation : NSObject <OSSystemExtensionRequestDelegate>
@end
@implementation Activation
- (OSSystemExtensionReplacementAction)request:(OSSystemExtensionRequest *)request
    actionForReplacingExtension:(OSSystemExtensionProperties *)existing
    withExtension:(OSSystemExtensionProperties *)ext {
    return OSSystemExtensionReplacementActionReplace;
}
- (void)requestNeedsUserApproval:(OSSystemExtensionRequest *)request { NSLog(@"Approve VeylumaCam in System Settings"); }
- (void)request:(OSSystemExtensionRequest *)request didFailWithError:(NSError *)error { NSLog(@"%@",error); }
- (void)request:(OSSystemExtensionRequest *)request didFinishWithResult:(OSSystemExtensionRequestResult)result {
    NSLog(@"VeylumaCam activation result: %ld",(long)result);
}
@end

void vey_activate(void) {
    static Activation *delegate;
    delegate = [Activation new];
    OSSystemExtensionRequest *request = [OSSystemExtensionRequest
        activationRequestForExtension:@"com.geecrumb.veylumacam.camera" queue:dispatch_get_main_queue()];
    request.delegate = delegate;
    [OSSystemExtensionManager.sharedManager submitRequest:request];
}

static CMIODeviceID device;
static CMIOStreamID sink;
static CMSimpleQueueRef queue;
static CMVideoFormatDescriptionRef desc;

static UInt32 ids(CMIOObjectID obj, UInt32 selector, UInt32 scope, CMIOObjectID *out, UInt32 max) {
    CMIOObjectPropertyAddress addr = {selector,scope,0};
    UInt32 used = 0;
    if (CMIOObjectGetPropertyData(obj,&addr,0,NULL,max*sizeof(*out),&used,out)) return 0;
    return used/sizeof(*out);
}
void vey_close(void) {
    if (queue) {
        CMIODeviceStopStream(device,sink);
        CFRelease(queue);
        queue=NULL;
    }
    if (desc) { CFRelease(desc); desc=NULL; }
}

int vey_open(void) {
    CMIOObjectID devs[128], streams[8];
    UInt32 count=ids(kCMIOObjectSystemObject,kCMIOHardwarePropertyDevices,kCMIOObjectPropertyScopeGlobal,devs,128);
    for (UInt32 i=0;i<count;i++) {
        CMIOObjectPropertyAddress a={kCMIODevicePropertyDeviceUID,kCMIOObjectPropertyScopeGlobal,0};
        CFStringRef uid=NULL;
        UInt32 used=0;
        if (CMIOObjectGetPropertyData(devs[i],&a,0,NULL,sizeof(uid),&used,&uid) || !uid) continue;
        Boolean match=CFEqual(uid,CFSTR("8228592B-BF29-4F29-A7DA-0FE1055E8401"));
        CFRelease(uid);
        if (!match) continue;
        if (!ids(devs[i],kCMIODevicePropertyStreams,kCMIODevicePropertyScopeOutput,streams,8)) continue;
        device=devs[i]; sink=streams[0];
        if (CMIOStreamCopyBufferQueue(sink,NULL,NULL,&queue) || !queue) return 2;
        if (CMIODeviceStartStream(device,sink)) { vey_close(); return 3; }
        return 0;
    }
    return 1;
}

int vey_send(const unsigned char *pixels) {
    if (!queue) return 1;
    if (CMSimpleQueueGetFullness(queue)>=1.0) return 0;
    @autoreleasepool {
        NSDictionary *opts=@{(__bridge NSString*)kCVPixelBufferIOSurfacePropertiesKey:@{}};
        CVPixelBufferRef pb=NULL;
        if (CVPixelBufferCreate(NULL,1280,720,kCVPixelFormatType_32BGRA,(__bridge CFDictionaryRef)opts,&pb)) return 2;
        if (CVPixelBufferLockBaseAddress(pb,0)) { CFRelease(pb); return 3; }
        unsigned char *out=CVPixelBufferGetBaseAddress(pb);
        for (int y=0;y<720;y++) memcpy(out+y*CVPixelBufferGetBytesPerRow(pb),pixels+y*5120,5120);
        CVPixelBufferUnlockBaseAddress(pb,0);
        if (!desc && CMVideoFormatDescriptionCreateForImageBuffer(NULL,pb,&desc)) { CFRelease(pb); return 4; }
        CMSampleTimingInfo timing={CMTimeMake(1,30),CMClockGetTime(CMClockGetHostTimeClock()),kCMTimeInvalid};
        CMSampleBufferRef sample=NULL;
        OSStatus status=CMSampleBufferCreateReadyWithImageBuffer(NULL,pb,desc,&timing,&sample);
        CFRelease(pb);
        if (status) return 5;
        if (CMSimpleQueueEnqueue(queue,sample)) { CFRelease(sample); return 6; }
        return 0;
    }
}
