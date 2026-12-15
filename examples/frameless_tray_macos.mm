#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <mote/window.hpp>
#include <exception>
#include <dispatch/dispatch.h>
#include "frameless_tray_ui.hpp"

@interface MoteTrayCanvas : NSView
@end
@implementation MoteTrayCanvas
- (void)drawRect:(NSRect)dirtyRect {
  (void)dirtyRect;
  CGContextRef context = [[NSGraphicsContext currentContext] CGContext];
  frameless_tray::paint(context, self.bounds);
}
// The native MoteContentView remains the hit target and owns window dragging.
- (NSView*)hitTest:(NSPoint)point { (void)point; return nil; }
@end

@interface MoteTrayTarget : NSObject {
@public
  mote::Window* window;
  mote::Application* app;
  NSWindow* nativeWindow;
}
- (void)show:(id)sender; - (void)hide:(id)sender; - (void)quit:(id)sender; - (void)toggle:(id)sender;
@end
@implementation MoteTrayTarget
- (void)show:(id)sender { (void)sender; try { window->show(); } catch (...) { std::terminate(); } }
- (void)hide:(id)sender { (void)sender; try { window->hide(); } catch (...) { std::terminate(); } }
- (void)quit:(id)sender { (void)sender; try { app->quit(); } catch (...) { std::terminate(); } }
- (void)toggle:(id)sender { (void)sender; try { if (nativeWindow.isVisible) window->hide(); else window->show(); } catch (...) { std::terminate(); } }
@end

namespace frameless_tray {
namespace { MoteTrayTarget* target; NSStatusItem* status; MoteTrayCanvas* canvas; id key_monitor; dispatch_block_t smoke_block; NSWindow* clipped_window; NSView* clipped_content; BOOL old_opaque; NSColor* old_background; BOOL old_masks; BOOL old_wants_layer; CGFloat old_radius; }
bool install(mote::NativeHandle host, mote::Window& w, mote::Application& a) {
  NSView* content=(__bridge NSView*)std::get<mote::CocoaHandle>(host).ns_view;
  clipped_window=content.window; clipped_content=content; old_opaque=clipped_window.opaque; old_background=clipped_window.backgroundColor; old_masks=content.layer.masksToBounds; old_wants_layer=content.wantsLayer; old_radius=content.layer.cornerRadius;
  clipped_window.opaque=NO; clipped_window.backgroundColor=[NSColor clearColor]; content.wantsLayer=YES; content.layer.cornerRadius=16.0; content.layer.masksToBounds=YES;
  canvas=[[MoteTrayCanvas alloc] initWithFrame:content.bounds];
  canvas.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
  canvas.wantsLayer=YES;
  [content addSubview:canvas positioned:NSWindowAbove relativeTo:nil];
  target=[MoteTrayTarget new]; target->window=&w; target->app=&a; target->nativeWindow=content.window;
  key_monitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* event) {
    if(event.window==target->nativeWindow && event.keyCode==53){try{target->app->quit();}catch(...){std::terminate();}return nil;}
    return event;
  }];
  status=[[NSStatusBar systemStatusBar] statusItemWithLength:NSSquareStatusItemLength];
  NSImage* image=[[NSImage alloc] initWithSize:NSMakeSize(18,18)]; [image lockFocus];
  [[NSColor colorWithCalibratedRed:.36 green:.78 blue:.63 alpha:1] setFill];
  [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(2,2,14,14) xRadius:5 yRadius:5] fill]; [image unlockFocus]; [image setTemplate:YES];
  status.button.image=image; status.button.target=target; status.button.action=@selector(toggle:);
  NSMenu* menu=[NSMenu new];
  NSArray* entries=@[@[@"Show",NSStringFromSelector(@selector(show:))],@[@"Hide",NSStringFromSelector(@selector(hide:))],@[@"Quit",NSStringFromSelector(@selector(quit:))]];
  for(NSArray* pair in entries){NSMenuItem* item=[[NSMenuItem alloc] initWithTitle:pair[0] action:NSSelectorFromString(pair[1]) keyEquivalent:@""];item.target=target;[menu addItem:item];}
  status.menu=menu;
  return YES;
}
bool available(){return status!=nil;}
void schedule_smoke(mote::Window& w,mote::Application& a){mote::Window* window_ptr=&w;mote::Application* app_ptr=&a;smoke_block=dispatch_block_create(static_cast<dispatch_block_flags_t>(0),^{@autoreleasepool{try{const bool valid=clipped_window&&!clipped_window.opaque&&canvas.superview.layer.masksToBounds&&canvas.superview.layer.cornerRadius==16.0;window_ptr->hide();window_ptr->show();app_ptr->quit(valid?0:1);}catch(...){std::terminate();}}});dispatch_after(dispatch_time(DISPATCH_TIME_NOW,120*NSEC_PER_MSEC),dispatch_get_main_queue(),smoke_block);}
void uninstall() {
  if(key_monitor){[NSEvent removeMonitor:key_monitor];key_monitor=nil;}
  if(smoke_block){dispatch_block_cancel(smoke_block);smoke_block=nil;}
  if(canvas){[canvas removeFromSuperview];canvas=nil;}
  if(clipped_window){clipped_content.layer.masksToBounds=old_masks;clipped_content.layer.cornerRadius=old_radius;clipped_content.wantsLayer=old_wants_layer;clipped_window.opaque=old_opaque;clipped_window.backgroundColor=old_background;clipped_window=nil;clipped_content=nil;old_background=nil;}
  if(status){[[NSStatusBar systemStatusBar] removeStatusItem:status];status=nil;}
  if(target){target->window=nullptr;target->app=nullptr;target->nativeWindow=nil;target=nil;}
}
}
