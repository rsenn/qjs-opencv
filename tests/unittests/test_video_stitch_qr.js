import * as cv from 'opencv';
import { assert, eq, tests } from './tinytest.js';

/* a textured image: overlapping filled shapes on a gradient of blocks */
function scene(w, h) {
  const img = cv.Mat.zeros(h, w, cv.CV_8UC3);
  let seed = 7;
  const rnd = n => (seed = (seed * 75 + 74) % 65537) % n;

  for(let i = 0; i < 260; i++)
    cv.rectangle(img, new cv.Point(rnd(w), rnd(h)), new cv.Point(rnd(w), rnd(h)), new cv.Scalar(rnd(256), rnd(256), rnd(256)), i % 3 ? 2 : -1);

  for(let i = 0; i < 120; i++) cv.circle(img, new cv.Point(rnd(w), rnd(h)), 3 + rnd(12), new cv.Scalar(rnd(256), rnd(256), rnd(256)), -1);

  return img;
}

tests({
  'KalmanFilter tracks a constant value'() {
    const kf = new cv.KalmanFilter(1, 1);

    kf.transitionMatrix = cv.matFromArray(1, 1, cv.CV_32F, [1]);
    kf.measurementMatrix = cv.matFromArray(1, 1, cv.CV_32F, [1]);
    kf.processNoiseCov = cv.matFromArray(1, 1, cv.CV_32F, [1e-4]);
    kf.measurementNoiseCov = cv.matFromArray(1, 1, cv.CV_32F, [0.1]);
    kf.errorCovPost = cv.matFromArray(1, 1, cv.CV_32F, [1]);

    let state;

    for(let i = 0; i < 40; i++) {
      kf.predict();
      state = kf.correct(cv.matFromArray(1, 1, cv.CV_32F, [5]));
    }

    assert(Math.abs(state.floatAt(0, 0) - 5) < 0.05);
    eq(kf.statePost.rows, 1);
  },
  'findTransformECC() finds a translation'() {
    const gray = new cv.Mat();

    cv.cvtColor(scene(200, 200), gray, cv.COLOR_BGR2GRAY);

    const templ = gray.roi(new cv.Rect(30, 30, 120, 120));
    const input = gray.roi(new cv.Rect(27, 28, 120, 120));
    const warp = new cv.Mat();
    const cc = cv.findTransformECC(templ, input, warp, cv.MOTION_TRANSLATION, { type: 3, maxCount: 200, epsilon: 1e-6 });

    assert(cc > 0.95);
    assert(Math.abs(warp.floatAt(0, 2) - 3) < 0.3);
    assert(Math.abs(warp.floatAt(1, 2) - 2) < 0.3);
  },
  'Stitcher joins two overlapping tiles'() {
    const whole = scene(900, 500);
    const tiles = [whole.roi(new cv.Rect(0, 0, 600, 500)), whole.roi(new cv.Rect(300, 0, 600, 500))];
    const pano = new cv.Mat();
    const status = cv.Stitcher.create(cv.Stitcher_SCANS).stitch(tiles, pano);

    eq(status, cv.Stitcher_OK);
    assert(Math.abs(pano.cols - 900) < 40);
  },
  'QRCodeDetector finds nothing in a blank image'() {
    const qr = new cv.QRCodeDetector();
    const blank = new cv.Mat(200, 200, cv.CV_8UC1, new cv.Scalar(255));
    const info = [];

    eq(qr.detectAndDecode(blank), '');
    eq(qr.detect(blank, new cv.Mat()), false);
    eq(qr.detectAndDecodeMulti(blank, info), false);
    eq(info.length, 0);
  },
  'QRCodeDetector reads tests/qrcode_hello.png'() {
    const img = cv.imread('tests/qrcode_hello.png', cv.IMREAD_GRAYSCALE);
    const qr = new cv.QRCodeDetector();
    const points = new cv.Mat();
    const info = [];

    eq(qr.detectAndDecode(img, points), 'hello qjs');
    eq(points.total(), 4);
    eq(qr.decode(img, points), 'hello qjs');
    eq(qr.detectAndDecodeMulti(img, info), true);
    eq(info[0], 'hello qjs');
  },
  'QRCodeDetector multi decoding into a StringVector'() {
    const img = cv.imread('tests/qrcode_hello.png', cv.IMREAD_GRAYSCALE);
    const qr = new cv.QRCodeDetector();
    const points = new cv.Mat();
    const info = new cv.StringVector();
    const straight = new cv.MatVector();

    eq(qr.detectAndDecodeMulti(img, info, points, straight), true);
    eq(info.size(), 1);
    eq(info.get(0), 'hello qjs');
    eq(straight.size(), 1);

    const again = [];

    eq(qr.decodeMulti(img, points, again), true);
    eq(again[0], 'hello qjs');
    qr.delete();
  },
});
