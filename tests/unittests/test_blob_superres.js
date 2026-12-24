import * as cv from 'opencv';
import { assert, eq, tests } from './tinytest.js';

/* white image with a small and a big black dot */
function dots() {
  const img = new cv.Mat(100, 200, cv.CV_8UC1, new cv.Scalar(255));

  cv.circle(img, new cv.Point(50, 50), 8, new cv.Scalar(0), -1);
  cv.circle(img, new cv.Point(140, 50), 30, new cv.Scalar(0), -1);
  return img;
}

tests({
  'SimpleBlobDetector takes params'() {
    const params = new cv.SimpleBlobDetector_Params();

    eq(params.filterByArea, true);
    params.minArea = 1000;
    params.maxArea = 10000;

    const detector = new cv.SimpleBlobDetector(params);
    const keypoints = [];

    detector.detect(dots(), keypoints);
    eq(keypoints.length, 1);
    eq(detector.getParams().minArea, 1000);

    detector.setParams({ minArea: 50 });
    keypoints.length = 0;
    cv.SimpleBlobDetector.create({ minArea: 50 }).detect(dots(), keypoints);
    assert(keypoints.length >= 1);
    eq(detector.getParams().minArea, 50);
  },
  'DnnSuperResImpl without a model'() {
    const sr = new cv.dnn_superres_DnnSuperResImpl();

    sr.setModel('espcn', 3);
    eq(sr.getScale(), 3);
    eq(sr.getAlgorithm(), 'espcn');

    let failed = false;

    try {
      sr.readModel('/nonexistent/model.pb');
    } catch(e) {
      failed = true;
    }

    eq(failed, true);
  },
  'calibrateCameraExtended() exists'() {
    eq(typeof cv.calibrateCameraExtended, 'function');
  },
  'readNetFromTensorflow() reports a bad model'() {
    for(const args of [['/nonexistent/model.pb'], [new ArrayBuffer(8)], ['/nonexistent/model.pb', undefined, 0]]) {
      let message = '';

      try {
        cv.readNetFromTensorflow(...args);
      } catch(e) {
        message = e.message;
      }

      assert(message.length > 0 && !/removed/.test(message));
    }
  },
  'blobFromImageWithParams() takes the image alone'() {
    const img = new cv.Mat(4, 6, cv.CV_8UC3, new cv.Scalar(1, 2, 3));

    assert(cv.dnn.blobFromImageWithParams(img).total() == 72);
    assert(cv.dnn.blobFromImagesWithParams([img, img]).total() == 144);
  },
});
