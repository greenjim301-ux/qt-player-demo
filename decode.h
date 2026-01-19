#ifndef __DECODE_H__
#define __DECODE_H__

#include <QtMultimedia/QVideoSink>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <QtQmlIntegration/qqmlintegration.h>

#include <deque>
#include <memory>
#include <queue>
#include <thread>
#include <unistd.h>

#include "blockque.h"
#include "decodethread.h"
#include "mediaframecb.h"

class CFFmpegDecoder : public QObject, public CMediaFrameCb {
	Q_OBJECT
	Q_DISABLE_COPY(CFFmpegDecoder)
	Q_PROPERTY(QString url READ url WRITE setUrl)
	Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink)
	Q_PROPERTY(int duration READ duration NOTIFY durationChanged FINAL)
	Q_PROPERTY(int position READ position WRITE setPosition NOTIFY positionChanged FINAL)
	Q_PROPERTY(bool seekable READ seekable NOTIFY seekableChanged FINAL)
	QML_NAMED_ELEMENT(CFFmpegDecoder)

public Q_SLOTS:
	void startDecode();
	void stopDecode();
	void setPosition(int position);
	void doPosition(int p);
	void pause();
	void resume();
	void decodeOne(int64_t pts);

public:
	CFFmpegDecoder(QObject *parent = nullptr) : QObject(parent) {}
	~CFFmpegDecoder() { stopDecode(); }

	QString url() { return m_url; }
	void setUrl(const QString &f) { m_url = f; }

	QVideoSink *videoSink() { return m_videoSink; }
	void setVideoSink(QVideoSink *s) { m_videoSink = s; }

	int duration() { return m_duration; }
	int position();
	bool seekable();

	void onVideoFrame(int64_t pts) override;

Q_SIGNALS:
	void positionChanged(int position);
	void durationChanged(int duration);
	void seekableChanged(bool b);

private:
	enum STATE {
		NONE = 0,
		PAUSE,
		RUNNING,
		DRAG,
		DRAGDONE,
		DRAGFAIL,
	};
	void readThread();

	QVideoSink *m_videoSink;
	QString m_url;
	std::atomic_bool m_stop = false;
	int m_dragPos = 0;
	int m_duration = 0;
	int m_frameInter = 0;
	std::atomic_int8_t m_state;
	int64_t m_firstPts = INT64_MAX;
	int64_t m_lastPts = INT64_MAX;
	int64_t m_targetPts;
	std::deque<int> m_dragQue;
	std::shared_ptr<CBlockQue> m_blockQue;
	std::unique_ptr<std::thread> m_readThread;
	std::unique_ptr<std::thread> m_dragThread;
	std::unique_ptr<CDecodeThread> m_decodeThread;
	std::mutex m_mutex;
	std::condition_variable m_cond;
};

#endif
