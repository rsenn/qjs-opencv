import { tests, eq } from './tinytest.js';
import * as cv from 'opencv';
import { encode, decode } from '../../js/cvChannel.js';

// getter-only cv classes survive encode() -> structured clone -> decode()

const roundTrip = v => decode(JSON.parse(JSON.stringify(encode(v))));

const check = (v, keys) => {
  const r = roundTrip(v);
  eq(r.constructor.name, v.constructor.name);
  for(const k of keys) eq(JSON.stringify(encode(r[k])), JSON.stringify(encode(v[k])));
};

tests({
  'Point, Size, Rect, Range, Line'() {
    check(new cv.Point(3, 4), ['x', 'y']);
    check(new cv.Size(5, 7), ['width', 'height']);
    check(new cv.Rect(1, 2, 3, 4), ['x', 'y', 'width', 'height']);
    check(new cv.Range(2, 9), ['start', 'end']);
    check(new cv.Line(1, 2, 3, 4), ['x1', 'y1', 'x2', 'y2']);
  },
  'RotatedRect, KeyPoint, DMatch'() {
    check(new cv.RotatedRect({ x: 1, y: 2 }, { width: 3, height: 4 }, 30), ['center', 'size', 'angle']);
    check(new cv.KeyPoint(new cv.Point(1, 2), 3, 4, 5, 6, 7), ['pt', 'size', 'angle', 'response', 'octave', 'class_id']);
    check(new cv.DMatch(1, 2, 3, 4), ['queryIdx', 'trainIdx', 'imgIdx', 'distance']);
  },
  'nested in a payload'() {
    const r = roundTrip({ method: 'blur', args: [new cv.Size(5, 5)] });
    eq(r.args[0].width, 5);
  },
});
