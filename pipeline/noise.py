"""One tileable picture with four kinds of noise (r fine, g medium, b broad, a cells), shared by every shader."""
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

from config import GAME

N = 512
rng = np.random.default_rng(11)


def band(low, high, slope):
    """Noise whose detail lies between two frequencies; it tiles because it is built from whole waves."""
    f = np.hypot(np.fft.fftfreq(N)[:, None] * N, np.fft.fftfreq(N)[None] * N)
    f[0, 0] = 1
    spectrum = np.fft.fft2(rng.normal(size=(N, N))) * f ** -slope * (f >= low) * (f <= high)
    out = np.fft.ifft2(spectrum).real
    order = np.argsort(np.argsort(out.ravel())).reshape(N, N) / (N * N - 1)     # even spread of values
    return order


points = rng.random((90, 2)) * N
grid = np.full((N, N), True)
grid[points[:, 0].astype(int), points[:, 1].astype(int)] = False
cells = ndi.distance_transform_edt(np.tile(grid, (3, 3)))[N:2 * N, N:2 * N]
layers = [band(12, 200, 0.7), band(4, 160, 1.3), band(1, 200, 1.9), np.clip(cells / cells.max(), 0, 1)]
Image.fromarray((np.dstack(layers) * 255).astype(np.uint8), "RGBA").save(GAME / "assets" / "noise.png")
