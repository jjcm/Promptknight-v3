// Run without switching the system cursor or changing display settings.
// Mirrors FMacCursor's use of a native, multi-resolution TIFF.
#import <AppKit/AppKit.h>
int main(int argc,const char* argv[])
{
    @autoreleasepool {
        NSString* folder=argc>1?[NSString stringWithUTF8String:argv[1]]:@"Content/Pointers";
        for(NSString* key in @[@"Arrow",@"Ready",@"Press"])
        {
            NSString* file=[[folder stringByAppendingPathComponent:key] stringByAppendingPathExtension:@"tiff"];
            NSImage* icon=[[NSImage alloc] initWithContentsOfFile:file];
            if(!icon || icon.representations.count!=2 || icon.size.width!=36 || icon.size.height!=36)return 1;
            BOOL large=NO,small=NO;
            for(NSImageRep* rep in icon.representations)
            {
                if(rep.size.width!=36 || rep.size.height!=36 || rep.pixelsWide!=rep.pixelsHigh)return 2;
                large|=rep.pixelsWide==72;
                small|=rep.pixelsWide==36;
            }
            if(!large || !small)return 3;
            const CGFloat hot=round(.085714*(icon.representations[0].size.width-1));
            NSCursor* cursor=[[NSCursor alloc] initWithImage:icon hotSpot:NSMakePoint(hot,hot)];
            if(!cursor || cursor.hotSpot.x!=3 || cursor.hotSpot.y!=3 || cursor.image.size.width!=36)return 4;
            printf("%s 36 points @1x + @2x, hotspot %.0f,%.0f\n",key.UTF8String,cursor.hotSpot.x,cursor.hotSpot.y);
        }
    }
    return 0;
}
