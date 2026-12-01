#include "titlebarreadback.h"

#include <cstring>

namespace KOS
{

TitlebarReadback::~TitlebarReadback()
{
    discard();
    if (m_buffer) glDeleteBuffers(1, &m_buffer);
}

void TitlebarReadback::discard()
{
    if (m_fence) glDeleteSync(m_fence);
    m_fence = nullptr;
    m_reusable = false;
}

bool TitlebarReadback::enqueue(GLuint framebuffer, const QSize &targetSize, const QRect &rect)
{
    if (pending() || rect.isEmpty()
        || !QRect(QPoint(), targetSize).contains(rect)) return false;

    GLint previousFbo = 0, previousBuffer = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousFbo);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &previousBuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, previousFbo);
        return false;
    }
    GLint sourceReadBuffer = 0;
    glGetIntegerv(GL_READ_BUFFER, &sourceReadBuffer);
    if (framebuffer) {
        GLint attachment = GL_NONE;
        glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                              GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &attachment);
        if (attachment == GL_NONE) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, previousFbo);
            return false;
        }
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    }
    // A caller may leave pack strides/skips configured. A tightly sized PBO
    // must not inherit those (including the previously bound pack buffer).
    // 调用方可能留下像素打包的步幅和跳过设置。按紧密排列分配的 PBO 不能继承这些设置，
    // 也不能沿用先前绑定的像素打包缓冲区。
    constexpr GLenum PackNames[] = {GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH,
                                    GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS};
    GLint pack[4];
    for (int i = 0; i < 4; ++i) {
        glGetIntegerv(PackNames[i], &pack[i]);
        glPixelStorei(PackNames[i], i == 0 ? 1 : 0);
    }
    if (!m_buffer) glGenBuffers(1, &m_buffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_buffer);
    const qsizetype bytes = qsizetype(rect.width()) * rect.height() * 4;
    const bool reuse = m_reusable && m_bytes == bytes;
    m_bytes = bytes;
    m_reusable = false;
    // Failed reads must leave transparent pixels, not undefined buffer bytes
    // which can look like an opaque black titlebar. Reuse bounded zero storage
    // while still orphaning the GPU buffer; never wait for its previous fence.
    // 读取失败时必须留下透明像素，未定义的缓冲区字节可能看起来像不透明的黑色标题栏。
    // 复用有大小上限的全零存储，同时为 GPU 缓冲区换一块存储，切勿等待上一次的栅栏。
    if (m_clearPixels.size() != m_bytes) m_clearPixels = QByteArray(m_bytes, '\0');
    // A successfully consumed fence proves this storage is idle. Reuse it;
    // canceled/timed-out transfers still orphan to avoid waiting on the GPU.
    // 成功消费栅栏后，说明这块存储已空闲，可以复用。取消或超时的传输仍须换一块存储，避免等待 GPU。
    if (reuse) glBufferSubData(GL_PIXEL_PACK_BUFFER, 0, m_bytes, m_clearPixels.constData());
    else glBufferData(GL_PIXEL_PACK_BUFFER, m_bytes, m_clearPixels.constData(), GL_STREAM_READ);
    glReadPixels(rect.x(), targetSize.height() - rect.y() - rect.height(),
                 rect.width(), rect.height(), GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    m_fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, previousBuffer);
    if (framebuffer) glReadBuffer(sourceReadBuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, previousFbo);
    for (int i = 0; i < 4; ++i) glPixelStorei(PackNames[i], pack[i]);
    // Submit without waiting; even a static window must eventually finish.
    // 提交后无需等待，即使窗口静止，传输最终也必须完成。
    glFlush();
    return pending();
}

bool TitlebarReadback::take(QByteArray &pixels)
{
    if (!pending()) return false;
    const GLenum status = glClientWaitSync(m_fence, 0, 0);
    if (status == GL_TIMEOUT_EXPIRED) return false;
    discard();
    if (status == GL_WAIT_FAILED) return false;

    GLint previousBuffer = 0;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &previousBuffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_buffer);
    const void *data = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, m_bytes, GL_MAP_READ_BIT);
    bool ok = false;
    if (data) {
        pixels.resize(m_bytes);
        std::memcpy(pixels.data(), data, size_t(m_bytes));
        ok = glUnmapBuffer(GL_PIXEL_PACK_BUFFER) == GL_TRUE;
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, previousBuffer);
    if (!ok) pixels.clear();
    m_reusable = ok;
    return ok;
}

} // namespace KOS
