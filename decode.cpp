#include <QtFFmpegMediaPluginImpl/private/qffmpegvideobuffer_p.h>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/private/qplatformaudiodevices_p.h>
#include <QtMultimedia/private/qvideoframe_p.h>

#include "decode.h"
#include "decodethread.h"

static enum AVPixelFormat hw_pix_fmt;

static enum AVPixelFormat GetHwFormat(AVCodecContext *ctx, const enum AVPixelFormat *pix_fmts) {
	const enum AVPixelFormat *p;

	for (p = pix_fmts; *p != AV_PIX_FMT_NONE; p++) {
		if (*p == hw_pix_fmt)
			return *p;
	}

	printf("Failed to get HW surface format.\n");
	return AV_PIX_FMT_NONE;
}

void CFFmpegDecoder::startDecode() {
	if (m_state == PAUSE) {
		resume();
	} else if (m_state == RUNNING) {
		// do nothing
	} else {
		stopDecode();
		m_readThread = std::make_unique<std::thread>(&CFFmpegDecoder::readThread, this);
	}
}

void CFFmpegDecoder::readThread() {
	m_stop = false;
	m_state = RUNNING;
	m_lastPts = m_firstPts = INT64_MAX;
	m_duration = m_dragPos = 0;

	AVFormatContext *fmtCtx = nullptr;
	const AVCodec *vCodec = nullptr;
	const AVCodec *aCodec = nullptr;
	AVPacket *pkt = nullptr;
	AVCodecContext *aCodecCtx = nullptr;
	AVCodecContext *codecCtx = nullptr;
	int ret;
	int vIdx, aIdx;

	ret = avformat_open_input(&fmtCtx, m_url.toStdString().c_str(), nullptr, nullptr);
	if (ret < 0) {
		printf("open %s failed %d", m_url.toStdString().c_str(), ret);
		return;
	}

	ret = avformat_find_stream_info(fmtCtx, nullptr);
	qInfo() << "avformat_find_stream_info" << ret;

	vIdx = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, &vCodec, 0);
	if (vIdx < 0) {
		qInfo() << "find video in" << m_url << av_err2str(vIdx);
		avformat_close_input(&fmtCtx);
		m_state = NONE;
		return;
	}

	aIdx = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, &aCodec, 0);
	if (aIdx < 0) {
		printf("find audio in %s failed %d", m_url.toStdString().c_str(), aIdx);
	}

	AVStream *st = fmtCtx->streams[vIdx];
	AVCodecParameters *codecpar = st->codecpar;

	m_duration = st->duration * 1000L * st->time_base.num / st->time_base.den;
	if (m_duration == 0)
		m_duration = fmtCtx->duration / 1000;

	if (st->nb_frames > 0)
		m_frameInter = m_duration / st->nb_frames;
	else
		m_frameInter = (1000.0f * (float)st->avg_frame_rate.den) / (float)st->avg_frame_rate.num;

	qInfo() << "duration" << m_duration << m_frameInter;

	emit durationChanged(m_duration);
	emit seekableChanged(seekable());

	codecCtx = avcodec_alloc_context3(vCodec);
	if (!codecCtx) {
		printf("avcodec_alloc_context3 failed\n");
		return;
	}

	ret = avcodec_parameters_to_context(codecCtx, codecpar);
	if (ret) {
		printf("avcodec_parameters_to_context failed\n");
		return;
	}

	// codecCtx->get_format = GetHwFormat;
	codecCtx->pkt_timebase = st->time_base;
	qInfo() << "time base" << codecCtx->pkt_timebase.num << "/" << codecCtx->pkt_timebase.den;

	ret = avcodec_open2(codecCtx, vCodec, nullptr);
	if (ret < 0) {
		printf("avcodec_open2 failed\n");
		return;
	}

	if (aIdx >= 0) {
		AVStream *aStream = fmtCtx->streams[aIdx];
		AVCodecParameters *aCodecpar = aStream->codecpar;

		aCodecCtx = avcodec_alloc_context3(aCodec);
		if (!aCodecCtx) {
			printf("avcodec_alloc_context3 failed\n");
			return;
		}

		ret = avcodec_parameters_to_context(aCodecCtx, aCodecpar);
		if (ret) {
			printf("avcodec_parameters_to_context failed\n");
			return;
		}

		// codecCtx->get_format = GetHwFormat;
		aCodecCtx->pkt_timebase = aStream->time_base;
		qInfo() << "audio time base" << aCodecCtx->pkt_timebase.num << "/"
		        << aCodecCtx->pkt_timebase.den;

		ret = avcodec_open2(aCodecCtx, aCodec, nullptr);
		if (ret < 0) {
			printf("avcodec_open2 failed\n");
			return;
		}
	}

	m_blockQue = std::make_shared<CBlockQue>(1000);
	m_decodeThread = std::make_unique<CDecodeThread>(m_videoSink, m_blockQue, this, codecCtx,
	                                                 aCodecCtx, vIdx, aIdx, m_frameInter);
	m_decodeThread->start();
	int counter = 0;

	while (!m_stop) {
		if (m_state == DRAG) {
			qInfo() << "into the drag";
			int64_t targetPts = (m_firstPts + (int64_t)m_dragPos) *
			                    (int64_t)codecCtx->pkt_timebase.den / 1000L *
			                    (int64_t)codecCtx->pkt_timebase.num;
			int n = av_seek_frame(fmtCtx, vIdx, targetPts, AVSEEK_FLAG_BACKWARD);

			if (n >= 0) {
				m_decodeThread->clearQue();
				m_targetPts = targetPts;
				m_state = DRAGDONE;
			} else {
				qInfo() << "drag failed";
				m_state = DRAGFAIL;
			}

			m_cond.notify_all();
		}

		if ((pkt = av_packet_alloc()) == nullptr || (ret = av_read_frame(fmtCtx, pkt)) < 0) {
			qInfo() << "read finish";
			if (pkt)
				av_packet_free(&pkt);

			std::unique_lock<std::mutex> lk(m_mutex);
			m_cond.wait(lk, [this] { return m_stop || m_state == DRAG; });
			continue;
		}

		if (pkt->stream_index == vIdx || pkt->stream_index == aIdx) {
			if (pkt->stream_index == vIdx && counter++ < 6)
				qInfo() << "pkt pts" << pkt->pts << "dts" << pkt->dts;

			m_blockQue->push(pkt);
		} else {
			av_packet_free(&pkt);
		}
	}

	m_decodeThread->stop();
	m_decodeThread.reset();

	avformat_close_input(&fmtCtx);
	avcodec_free_context(&codecCtx);
	avcodec_free_context(&aCodecCtx);

	qInfo() << "recv thread exit";
}

void CFFmpegDecoder::stopDecode() {
	if (m_blockQue)
		m_blockQue->stop();

	if (m_decodeThread) {
		m_decodeThread->stop();
	}

	if (m_readThread) {
		m_stop = true;
		m_cond.notify_all();

		m_readThread->join();
		m_readThread.reset();
	}

	if (m_dragThread) {
		m_dragThread->join();
		m_dragThread = nullptr;
	}

	m_decodeThread = nullptr;
	m_blockQue = nullptr;
	m_state = NONE;
	m_lastPts = m_firstPts = INT64_MAX;
	m_duration = m_dragPos = 0;

	emit seekableChanged(false);
	emit positionChanged(0);
	emit durationChanged(0);
}

int CFFmpegDecoder::position() { return m_lastPts - m_firstPts; }

bool CFFmpegDecoder::seekable() { return m_duration > 0; }

void CFFmpegDecoder::onVideoFrame(int64_t pts) {
	if (m_firstPts == INT64_MAX) {
		m_firstPts = pts;
		qInfo() << "video first pts" << pts;
	}

	m_lastPts = pts;
	emit positionChanged(position());
}

void CFFmpegDecoder::doPosition(int p) {
	qInfo() << "do position " << p;
	if (abs(p - position()) < m_frameInter * 3) {
		qInfo() << "no drage inter <" << m_frameInter * 3;
		return;
	}

	if (m_blockQue)
		m_blockQue->enableCap(false);

	this->pause();

	{
		std::unique_lock<std::mutex> lk(m_mutex);
		m_state = DRAG;
		m_dragPos = p;
		m_cond.notify_all();
		m_cond.wait(lk, [this] { return m_stop || (m_state == DRAGDONE || m_state == DRAGFAIL); });
	}

	if (m_state == DRAGDONE) {
		this->decodeOne(m_targetPts);
	} else {
		this->resume();
	}

	if (m_blockQue)
		m_blockQue->enableCap(true);

	qInfo() << "set position finish" << p / 1000 << position() / 1000;
}

void CFFmpegDecoder::setPosition(int p) {
	// qInfo() << "set position" << p;

	{
		std::unique_lock<std::mutex> lk(m_mutex);
		m_dragQue.push_back(p);
		m_cond.notify_all();
	}

	if (!m_dragThread)
		m_dragThread = std::make_unique<std::thread>([this]() {
			for (;;) {
				int pos;
				{
					std::unique_lock<std::mutex> lk(m_mutex);
					m_cond.wait(lk, [this]() { return m_stop || !m_dragQue.empty(); });

					if (m_stop) {
						m_dragQue.clear();
						return;
					}

					pos = m_dragQue.back();
					m_dragQue.clear();
				}

				doPosition(pos);
			}
		});
}

void CFFmpegDecoder::pause() {
	if (m_decodeThread) {
		m_decodeThread->pause();
		m_state = PAUSE;
	}
}

void CFFmpegDecoder::resume() {
	if (m_decodeThread) {
		m_decodeThread->resume();
		m_state = RUNNING;
	}
}

void CFFmpegDecoder::decodeOne(int64_t pts) {
	if (m_decodeThread) {
		m_decodeThread->decodeOne(pts);
		m_state = PAUSE;
	}
}
