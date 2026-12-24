import { tests, eq } from './tinytest.js';
import * as cv from 'opencv';

// call shapes as written for opencv.js

const ones = () => cv.matFromArray(2, 32, cv.CV_8U, Array(64).fill(1));

tests({
  'DescriptorMatcher.match(query, train, matches)'() {
    const m = new cv.DMatchVector();

    cv.BFMatcher.create(cv.NORM_HAMMING).match(ones(), ones(), m);
    eq(m.size(), 2);

    const a = [];

    new cv.BFMatcher(cv.NORM_HAMMING, false).match(ones(), ones(), a);
    eq(a.length, 2);
  },
  'connectedComponents(image, labels)'() {
    const img = cv.matFromArray(1, 3, cv.CV_8U, [1, 0, 1]);
    const labels = new cv.Mat();

    eq(cv.connectedComponents(img, labels), 3);
    eq(labels.type(), cv.CV_32S);
    eq(cv.connectedComponentsWithStats(img, labels, new cv.Mat(), new cv.Mat()), 3);
  },
  'HoughLines into a Mat'() {
    const img = cv.Mat.zeros(50, 50, cv.CV_8U);
    const lines = new cv.Mat();

    cv.line(img, new cv.Point(0, 0), new cv.Point(49, 49), new cv.Scalar(255), 1);
    cv.HoughLines(img, lines, 1, Math.PI / 180, 20);
    eq(lines.type(), cv.CV_32FC2);
    eq(lines.rows > 0, true);
  },
  'split() and merge() with a MatVector'() {
    const channels = new cv.MatVector();
    const merged = new cv.Mat();

    cv.split(new cv.Mat(2, 2, cv.CV_8UC3, new cv.Scalar(1, 2, 3)), channels);
    eq(channels.size(), 3);
    cv.merge(channels, merged);
    eq(Array.from(merged.data.slice(0, 3)).join(), '1,2,3');
  },
  'normalize() with a mask'() {
    const src = cv.matFromArray(1, 3, cv.CV_8U, [10, 20, 30]);
    const dst = cv.Mat.zeros(1, 3, cv.CV_8U);

    cv.normalize(src, dst, 0, 255, cv.NORM_MINMAX, -1, cv.matFromArray(1, 3, cv.CV_8U, [1, 1, 0]));
    eq(Array.from(dst.data).join(), '0,255,0');
  },
  'drawing defaults: 1px outline, LINE_8, shift'() {
    const img = cv.Mat.zeros(21, 21, cv.CV_8U);
    const gray = () => Array.from(img.data).filter(v => v != 0 && v != 255).length;

    cv.circle(img, new cv.Point(10, 10), 8, new cv.Scalar(255));
    eq(img.ucharAt(10, 10), 0);
    eq(gray(), 0);
    cv.ellipse(img, new cv.Point(10, 10), new cv.Size(5, 3), 0, 0, 360, new cv.Scalar(255));
    eq(img.ucharAt(10, 10), 0);
    cv.line(img, new cv.Point(0, 0), new cv.Point(20, 7), new cv.Scalar(255));
    eq(gray(), 0);

    img.setTo(0);
    cv.circle(img, new cv.Point(20, 20), 8, new cv.Scalar(255), -1, cv.LINE_8, 1);
    eq(img.ucharAt(10, 10), 255);
    eq(img.ucharAt(20, 20), 0);
  },
  'arrowedLine(), approxPolyN(), oilPainting()'() {
    const img = cv.Mat.zeros(40, 40, cv.CV_8U);

    cv.arrowedLine(img, new cv.Point(5, 20), new cv.Point(35, 20), new cv.Scalar(255));
    eq(img.ucharAt(20, 20), 255);
    eq(cv.countNonZero(img) > 31, true);

    const square = cv.matFromArray(8, 1, cv.CV_32SC2, [0, 0, 10, 0, 20, 0, 20, 10, 20, 20, 10, 20, 0, 20, 0, 10]);
    const quad = new cv.Mat();

    cv.approxPolyN(square, quad, 4);
    eq(quad.total(), 4);

    const out = new cv.Mat();

    cv.oilPainting(new cv.Mat(16, 16, cv.CV_8UC3, new cv.Scalar(9, 9, 9)), out, 3, 1);
    eq(out.ucharAt(8, 8), 9);
  },
  'bm3dDenoising() runs or reports the missing nonfree build'() {
    const src = new cv.Mat(32, 32, cv.CV_8UC1, new cv.Scalar(9));
    const dst = new cv.Mat();

    try {
      cv.bm3dDenoising(src, dst, 3);
      eq(dst.ucharAt(16, 16), 9);
    } catch(e) {
      eq(/non-free|NONFREE/i.test(e.message), true);
    }
  },
  'ucharPtr(row, col) is one element, ucharPtr(row) the row'() {
    const m = cv.matFromArray(2, 3, cv.CV_8UC3, [...Array(18).keys()]);

    eq(m.ucharPtr(1).length, 9);
    eq(m.ucharPtr(1, 2).length, 3);
    eq(m.ucharPtr(1, 2)[0], 15);

    m.ucharPtr(0, 1)[2] = 99;
    eq(m.ucharAt(0, 5), 99);
  },
});
