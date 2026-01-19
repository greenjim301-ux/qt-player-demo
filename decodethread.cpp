#include "decodethread.h"
#include <QtMultimedia/private/qvideoframe_p.h>
#include <unistd.h>

void CDecodeThread::start() {
	if (m_worker) {
		this->resume();
		return;
	}

	m_worker = std::make_unique<std::thread>(&CDecodeThread::doDecode, this);
	m_audioThread = std::make_unique<CAudioThread>();
	m_audioThread->start();
}

void CDecodeThread::stop() {
	if (m_worker) {
		m_stop = true;
		m_cond.notify_all();
		m_worker->join();
		m_worker = nullptr;
	}

	if (m_audioThread) {
		m_audioThread->stop();
		m_audioThread = nullptr;
	}
}

void CDecodeThread::pause() {
	if (!m_pause) {
		m_pause = true;
		std::unique_lock<std::mutex> lk(m_mutex);
		m_cond.wait(lk, [this] { return m_stop || m_state == PAUSE; });
	}

	m_audioThread->pause();
}

void CDecodeThread::resume() {
	if (m_pause) {
		m_pause = false;
		m_cond.notify_one();

		std::unique_lock<std::mutex> lk(m_mutex);
		m_cond.wait(lk, [this] { return m_stop || m_state == RUNNING; });
	}

	m_audioThread->resume();
}

void CDecodeThread::decodeOne(int64_t pts) {
	m_targetPts = pts;
	m_decodeOne = true;
	this->resume();

	{
		std::unique_lock<std::mutex> lk(m_mutex);
		m_cond.wait(lk, [this] { return m_stop || m_state == PAUSE; });
		if (m_stop)
			return;
	}

	this->pause();
}

static void clear_ctx_buffer(AVCodecContext *ctx) {
	avcodec_send_packet(ctx, nullptr);
	QFFmpeg::AVFrameUPtr frame = QFFmpeg::makeAVFrame();
	while (avcodec_receive_frame(ctx, frame.get()) >= 0) {
		frame = QFFmpeg::makeAVFrame();
	}
	avcodec_flush_buffers(ctx);
}

void CDecodeThread::clearQue() {
	m_queue->clear();
	m_audioThread->clearQue();

	clear_ctx_buffer(m_codecCtx);
	if (m_aCodecCtx)
		clear_ctx_buffer(m_aCodecCtx);
}

void CDecodeThread::doDecode() {
	while (!m_stop) {
		if (m_pause) {
			m_state = PAUSE;
			m_cond.notify_one();

			std::unique_lock<std::mutex> lk(m_mutex);
			m_cond.wait(lk, [this] { return m_stop || !m_pause; });

			if (m_stop)
				return;

			m_state = RUNNING;
			m_lastTime = INT64_MAX;
			m_cond.notify_one();
		}

		AVPacket *pkt = m_queue->pop();
		if (!pkt) {
			continue;
		}

		bool isVideo = pkt->stream_index == m_vIdx;
		AVCodecContext *codecCtx = isVideo ? m_codecCtx : m_aCodecCtx;

		int ret = avcodec_send_packet(codecCtx, pkt);
		if (ret < 0) {
			printf("avcodec_send_packet failed %s\n", av_err2str(ret));
		}
		av_packet_free(&pkt);

		QFFmpeg::AVFrameUPtr frame = QFFmpeg::makeAVFrame();

		while (avcodec_receive_frame(codecCtx, frame.get()) >= 0) {
			int64_t pts = frame->pts * 1000L * (int64_t)codecCtx->pkt_timebase.num /
			              (int64_t)codecCtx->pkt_timebase.den;

			if (isVideo)
				this->onVideoFrame(std::move(frame), pts);
			else if (m_decodeOne) {
				//
			} else
				m_audioThread->pushFrame(std::move(frame), pts);

			frame = QFFmpeg::makeAVFrame();
		}
	}
}

void CDecodeThread::onVideoFrame(QFFmpeg::AVFrameUPtr frame, int64_t pts) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	int64_t curTime = ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
	bool d1 = m_decodeOne;

	if (m_lastTime == INT64_MAX || d1) {
		m_lastTime = curTime;
		m_lastPts = pts;
		// do render
	} else {
		int64_t d = pts - m_lastPts;
		if (d < 0) {
			qInfo() << "xxxxxxxxxxxxxxxx" << pts << m_lastPts;
			d = m_frameInter;
		}
		int64_t shouldTime = m_lastTime + d;

		if (shouldTime <= curTime) {
			// do render
			// qInfo() << "xxxxxxxxxxxxxxxx" << shouldTime << curTime;
			// m_lastTime = curTime;
			// m_lastPts = pts;
		} else {
			// wait
			usleep((shouldTime - curTime) * 1000L);
			m_lastTime = shouldTime;
			m_lastPts = pts;
		}
	}

	auto buffer = std::make_unique<QFFmpegVideoBuffer>(std::move(frame));
	QVideoFrameFormat format(buffer->size(), buffer->pixelFormat());
	format.setColorSpace(buffer->colorSpace());
	format.setColorTransfer(buffer->colorTransfer());
	format.setColorRange(buffer->colorRange());
	format.setMaxLuminance(buffer->maxNits());
	QVideoFrame videoFrame = QVideoFramePrivate::createFrame(std::move(buffer), format);

	if (d1) {
		// qInfo() << "pts" << pts << "target" << m_targetPts;
		int dd = abs(pts - m_targetPts);

		if (dd <= m_frameInter * 3 || ++m_d1cnt == 10000 / m_frameInter) {
			qInfo() << "pts" << pts << "target" << m_targetPts << "cnt" << m_d1cnt;

			m_videoSink->setVideoFrame(videoFrame);
			m_frameCb->onVideoFrame(pts);

			m_decodeOne = false;
			m_d1cnt = 0;
			m_pause = true;
			m_state = PAUSE;
			m_cond.notify_one();
		}
	} else {
		m_videoSink->setVideoFrame(videoFrame);
		m_frameCb->onVideoFrame(pts);
	}
}