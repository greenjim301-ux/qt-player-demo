#include "audiothread.h"
#include <QtMultimedia/private/qplatformaudiodevices_p.h>
#include <unistd.h>

void CAudioThread::start() {
	if (m_worker) {
		this->resume();
		return;
	}

	m_worker = std::make_unique<std::thread>(&CAudioThread::doOutput, this);
}

void CAudioThread::stop() {
	if (m_worker) {
		m_stop = true;
		m_cond.notify_all();
		m_worker->join();
		m_worker = nullptr;
	}

	if (m_ioDevice) {
		m_audioSink->stop();
		m_audioSink = nullptr;
		m_ioDevice = nullptr;
	}

	qInfo() << m_bufQue.size();
	while (m_bufQue.size()) {
		SBuf &sb = m_bufQue.front();
		delete[] sb.buf;
		m_bufQue.pop();
	}

	while (m_queue.size()) {
		SBuf &sb = m_queue.front().buf;
		if (sb.buf)
			delete[] sb.buf;
		m_queue.pop();
	}

	if (m_swrCtx)
		swr_free(&m_swrCtx);
}

void CAudioThread::pause() {
	if (!m_pause) {
		m_pause = true;
		std::unique_lock<std::mutex> lk(m_mutex);
		m_cond.wait(lk, [this] { return m_stop || m_state == PAUSE; });
	}
}

void CAudioThread::resume() {
	if (m_pause) {
		m_pause = false;
		m_cond.notify_one();

		std::unique_lock<std::mutex> lk(m_mutex);
		m_cond.wait(lk, [this] { return m_stop || m_state == RUNNING; });
	}
}

void CAudioThread::pushFrame(QFFmpeg::AVFrameUPtr frame, int64_t pts) {
	std::unique_lock<std::mutex> lk(m_mutex);
	m_queue.push({std::move(frame), pts, {nullptr, 0, 0, 0}});
	m_cond.notify_one();
}

void CAudioThread::clearQue() {
	std::unique_lock<std::mutex> lk(m_mutex);
	while (m_queue.size())
		m_queue.pop();
}

void CAudioThread::doOutput() {
	AVSampleFormat dstFmt;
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

		std::unique_lock<std::mutex> lk(m_mutex);
		m_cond.wait_for(lk, std::chrono::milliseconds(20),
		                [this] { return m_stop || !m_queue.empty(); });
		if (m_queue.empty())
			continue;

		if (m_stop)
			return;

		SAudioFrame &af = m_queue.front();
		lk.unlock();

		QFFmpeg::AVFrameUPtr &frame = af.frame;

		if (!m_ioDevice) {
			std::unique_ptr<QPlatformAudioDevices> plat = QPlatformAudioDevices::create();
			qInfo() << plat->backendName();

			QList<QAudioDevice> devs = plat->audioOutputs();
			for (auto &d : devs) {
				qInfo() << d.id() << d.description() << d.maximumChannelCount()
				        << d.maximumSampleRate() << d.supportedSampleFormats();
				if (!d.isDefault())
					continue;

				QAudioFormat f = d.preferredFormat();

				f.setSampleRate(frame->sample_rate);
				f.setChannelConfig(QAudioFormat::defaultChannelConfigForChannelCount(
				    frame->ch_layout.nb_channels));

				AVSampleFormat fmt = AVSampleFormat(frame->format);
				int planar = av_sample_fmt_is_planar(fmt);
				dstFmt = planar ? av_get_packed_sample_fmt(fmt) : fmt;
				qInfo() << "dst fmt" << dstFmt;

				switch (dstFmt) {
				case AV_SAMPLE_FMT_FLT:
					f.setSampleFormat(QAudioFormat::Float);
					break;

				default: {
					qInfo() << "unknown fmt";
					continue;
				} break;
				}

				if (!d.isFormatSupported(f))
					continue;

				if (planar && !m_swrCtx) {
					int ret = swr_alloc_set_opts2(
					    &m_swrCtx, &frame->ch_layout, dstFmt, frame->sample_rate, &frame->ch_layout,
					    AVSampleFormat(frame->format), frame->sample_rate, 0, nullptr);
					if (ret < 0) {
						qInfo() << "swr_alloc_set_opts2 err" << ret;
					}

					if (m_swrCtx) {
						ret = swr_init(m_swrCtx);
						if (ret < 0) {
							qInfo() << "swr_init err" << ret;
							swr_free(&m_swrCtx);
						}
					}
				}

				m_audioSink = std::make_unique<QAudioSink>(d, f, nullptr);
				m_ioDevice = m_audioSink->start();
				break;
			}
		}

		SBuf &sb = af.buf;
		if (m_swrCtx && sb.buf == nullptr) {
			int calcSamples = swr_get_out_samples(m_swrCtx, frame->nb_samples);
			int bytesPerSample = av_get_bytes_per_sample(dstFmt);
			int needSize = bytesPerSample * calcSamples * frame->ch_layout.nb_channels;

			if (m_bufQue.empty()) {
				sb = {new uint8_t[needSize], needSize, 0, 0};
			} else {
				sb = m_bufQue.front();
				m_bufQue.pop();
				if (sb.size < needSize) {
					delete[] sb.buf;
					sb = {new uint8_t[needSize], needSize, 0, 0};
				} else {
					sb.offset = 0;
				}
			}

			const int outSamples = swr_convert(m_swrCtx, &sb.buf, frame->nb_samples,
			                                   frame->extended_data, frame->nb_samples);
			if (outSamples <= 0) {
				qInfo() << frame->nb_samples << outSamples << av_err2str(outSamples);
			} else
				sb.datasize = bytesPerSample * outSamples * frame->ch_layout.nb_channels;
		}

		if (m_ioDevice) {
			struct timespec ts;
			clock_gettime(CLOCK_MONOTONIC, &ts);
			int64_t curTime = ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
			int64_t lastTime, lastPts;

			if (m_lastTime == INT64_MAX) {
				lastTime = curTime;
				lastPts = af.pts;
				// do render
			} else {
				int64_t d = af.pts - m_lastPts;
				int64_t shouldTime = m_lastTime + d;

				if (shouldTime <= curTime) {
					// do render
				} else {
					// wait
					usleep((shouldTime - curTime) * 1000L);
				}

				lastTime = shouldTime;
				lastPts = af.pts;
			}

			size_t size = sb.buf ? sb.datasize : frame->linesize[0];
			uint8_t *databuf = sb.buf ? sb.buf : frame->data[0];

			int ret = m_ioDevice->write((const char *)databuf + sb.offset, size - sb.offset);

			lk.lock();
			if (ret > 0) {
				sb.offset += ret;
				if (sb.offset == size) {
					m_lastTime = lastTime;
					m_lastPts = lastPts;
					if (sb.buf)
						m_bufQue.push(sb);
					m_queue.pop();
				}
			}
		}
	}
}
