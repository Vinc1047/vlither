// A GIF's frames one after another, each as it is shown (RGBA), without holding them all (stb_image.c).
#ifndef STB_GIF_FRAMES_H
#define STB_GIF_FRAMES_H

typedef struct stbi_gif_reader stbi_gif_reader;

// NULL when the bytes are not a GIF. The bytes must outlive the reader.
stbi_gif_reader* stbi_gif_open(const unsigned char* bytes, int len);
// The next frame (w x h, valid until the next call) and its time in milliseconds; NULL after the last.
const unsigned char* stbi_gif_next(stbi_gif_reader* r, int* w, int* h, int* delay);
void stbi_gif_close(stbi_gif_reader* r);

#endif
