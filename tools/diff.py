"""How far pictures are from the first: share of pixels changed, mean and largest difference. usage: diff.py <a.png> <b.png> ..."""
import sys
from PIL import Image, ImageChops
a = Image.open(sys.argv[1]).convert('RGB')
for p in sys.argv[2:]:
    h = ImageChops.difference(a, Image.open(p).convert('RGB')).convert('L').histogram(); n = sum(h)
    print(f'{p}: {100 * sum(h[4:]) / n:.2f}% changed, mean {sum(i * c for i, c in enumerate(h)) / n:.3f}, max {max(i for i, c in enumerate(h) if c)}')
