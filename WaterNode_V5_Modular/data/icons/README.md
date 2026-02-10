# PWA Icons

Place your icon files here:
- `icon-192.png` - 192x192px PNG
- `icon-512.png` - 512x512px PNG

## Quick Icon Generation

You can create icons using an online tool like:
- https://icon.kitchen/
- https://www.pwabuilder.com/imageGenerator

Or create them programmatically with ImageMagick:

```bash
# Create a simple placeholder
convert -size 192x192 xc:#1f2937 -font Arial -pointsize 80 -fill white -gravity center -annotate +0+0 "WN" icon-192.png
convert -size 512x512 xc:#1f2937 -font Arial -pointsize 200 -fill white -gravity center -annotate +0+0 "WN" icon-512.png
```

## Current Files
- These placeholder files should be replaced with your actual icons
- Recommended design: Blue/water themed with WaterNode logo
- Format: PNG with transparency
