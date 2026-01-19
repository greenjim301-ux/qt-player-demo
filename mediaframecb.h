#ifndef __MEDIAFRAMECB_H__
#define __MEDIAFRAMECB_H__

#include <QtFFmpegMediaPluginImpl/private/qffmpegvideobuffer_p.h>

class CMediaFrameCb {
public:
	virtual void onVideoFrame(int64_t pts) = 0;
};

#endif