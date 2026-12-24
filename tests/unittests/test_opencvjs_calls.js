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
});
