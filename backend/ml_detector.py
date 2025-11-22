import cv2
import numpy as np
from io import BytesIO

class RedDetector:
    def __init__(self, threshold_percentage=1.0):
        """
        Red detector using OpenCV
        threshold_percentage: Minimum % of red pixels to classify as 'suspected'
        """
        self.threshold = threshold_percentage

    def detect_red(self, image_bytes):
        """
        Detect red color in image
        Returns: (has_red: bool, red_percentage: float)
        """
        try:
            # Decode image
            nparr = np.frombuffer(image_bytes, np.uint8)
            img = cv2.imdecode(nparr, cv2.IMREAD_COLOR)

            if img is None:
                return False, 0.0

            # Convert BGR to HSV
            hsv = cv2.cvtColor(img, cv2.COLOR_BGR2HSV)

            # Red color ranges in HSV
            # Red wraps around in HSV (0-10 and 170-180)
            lower_red1 = np.array([0, 100, 100])
            upper_red1 = np.array([10, 255, 255])

            lower_red2 = np.array([160, 100, 100])
            upper_red2 = np.array([180, 255, 255])

            # Create masks
            mask1 = cv2.inRange(hsv, lower_red1, upper_red1)
            mask2 = cv2.inRange(hsv, lower_red2, upper_red2)

            # Combine masks
            red_mask = cv2.bitwise_or(mask1, mask2)

            # Calculate red pixel percentage
            total_pixels = img.shape[0] * img.shape[1]
            red_pixels = cv2.countNonZero(red_mask)
            red_percentage = (red_pixels / total_pixels) * 100

            # Check threshold
            has_red = red_percentage >= self.threshold

            print(f"Red detection: {red_percentage:.2f}% - {'SUSPECTED' if has_red else 'CAPTURED'}")

            return has_red, round(red_percentage, 2)

        except Exception as e:
            print(f"Error in red detection: {e}")
            return False, 0.0
