import sys
from PIL import Image
import PIL.ImageOps
print ("sys.argv[1]",sys.argv[1])
image = Image.open(sys.argv[1])
image = image.convert("L")
inverted_image = PIL.ImageOps.invert(image)
inverted_image = inverted_image.convert("RGB")
inverted_image.save('out.png')
