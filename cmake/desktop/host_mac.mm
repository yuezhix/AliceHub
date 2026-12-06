// macOS parts of the desktop host (Cocoa): file picker, opening files,
// hiding the window while a game runs, full screen and the menu bar.
// Called on the UI thread from host.cc.
#import <Cocoa/Cocoa.h>

#include <string>

std::string mac_pick_path(int kind, const char *title)
{
    @autoreleasepool {
        NSOpenPanel *panel = [NSOpenPanel openPanel];
        panel.canChooseDirectories = kind == 0;
        panel.canChooseFiles = kind != 0;
        panel.allowsMultipleSelection = NO;
        panel.resolvesAliases = YES;
        if (title && *title)
            panel.message = [NSString stringWithUTF8String:title];
        if ([panel runModal] != NSModalResponseOK || !panel.URL)
            return std::string();
        const char *path = panel.URL.fileSystemRepresentation;
        return path ? std::string(path) : std::string();
    }
}

bool mac_open_path(const char *path)
{
    @autoreleasepool {
        NSString *string = [NSString stringWithUTF8String:path];
        if (!string)
            return false;
        BOOL directory = NO;
        if (![[NSFileManager defaultManager] fileExistsAtPath:string isDirectory:&directory])
            return false;
        return [[NSWorkspace sharedWorkspace] openURL:[NSURL fileURLWithPath:string isDirectory:directory]];
    }
}

void mac_window_show(void *window, bool show)
{
    NSWindow *win = (__bridge NSWindow *)window;
    if (!win)
        return;
    if (show) {
        [win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
    } else {
        [win orderOut:nil];
    }
}

void mac_window_fullscreen(void *window, bool on)
{
    NSWindow *win = (__bridge NSWindow *)window;
    if (!win)
        return;
    bool now = (win.styleMask & NSWindowStyleMaskFullScreen) != 0;
    if (now != on)
        [win toggleFullScreen:nil];
}

static NSMenuItem *item(NSString *title, SEL action, NSString *key)
{
    return [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
}

// The standard menus: Quit and Hide, and Edit so that Cmd+C/V/X/A/Z work in
// the page's text fields.
void mac_setup_menu(bool chinese)
{
    @autoreleasepool {
        NSMenu *bar = [[NSMenu alloc] init];

        NSMenuItem *appItem = [[NSMenuItem alloc] init];
        NSMenu *app = [[NSMenu alloc] initWithTitle:@"AliceHub"];
        [app addItem:item(chinese ? @"隐藏 AliceHub" : @"Hide AliceHub", @selector(hide:), @"h")];
        NSMenuItem *others = item(chinese ? @"隐藏其他" : @"Hide Others", @selector(hideOtherApplications:), @"h");
        others.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
        [app addItem:others];
        [app addItem:[NSMenuItem separatorItem]];
        [app addItem:item(chinese ? @"退出 AliceHub" : @"Quit AliceHub", @selector(terminate:), @"q")];
        appItem.submenu = app;
        [bar addItem:appItem];

        NSMenuItem *editItem = [[NSMenuItem alloc] init];
        NSMenu *edit = [[NSMenu alloc] initWithTitle:chinese ? @"编辑" : @"Edit"];
        [edit addItem:item(chinese ? @"撤销" : @"Undo", NSSelectorFromString(@"undo:"), @"z")];
        NSMenuItem *redo = item(chinese ? @"重做" : @"Redo", NSSelectorFromString(@"redo:"), @"z");
        redo.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
        [edit addItem:redo];
        [edit addItem:[NSMenuItem separatorItem]];
        [edit addItem:item(chinese ? @"剪切" : @"Cut", @selector(cut:), @"x")];
        [edit addItem:item(chinese ? @"拷贝" : @"Copy", @selector(copy:), @"c")];
        [edit addItem:item(chinese ? @"粘贴" : @"Paste", @selector(paste:), @"v")];
        [edit addItem:item(chinese ? @"全选" : @"Select All", @selector(selectAll:), @"a")];
        editItem.submenu = edit;
        [bar addItem:editItem];

        NSMenuItem *windowItem = [[NSMenuItem alloc] init];
        NSMenu *window = [[NSMenu alloc] initWithTitle:chinese ? @"窗口" : @"Window"];
        [window addItem:item(chinese ? @"最小化" : @"Minimize", @selector(performMiniaturize:), @"m")];
        NSMenuItem *full = item(chinese ? @"进入全屏幕" : @"Enter Full Screen", @selector(toggleFullScreen:), @"f");
        full.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
        [window addItem:full];
        windowItem.submenu = window;
        [bar addItem:windowItem];
        NSApp.windowsMenu = window;

        NSApp.mainMenu = bar;
    }
}
