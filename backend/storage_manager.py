import os
import json
import base64
from pathlib import Path
from typing import Dict, Optional
from datetime import datetime

class StorageManager:
    """Manages persistent storage of images and metadata"""

    def __init__(self, base_path: str = "storage"):
        self.base_path = Path(base_path)
        self.images_path = self.base_path / "images"
        self.metadata_file = self.base_path / "metadata.json"

        # Create directory structure
        self.categories = ["manual", "suspected", "warned", "approved", "live", "captured"]
        self._init_storage()

    def _init_storage(self):
        """Initialize storage directories"""
        # Create base directories
        self.base_path.mkdir(exist_ok=True)
        self.images_path.mkdir(exist_ok=True)

        # Create category folders
        for category in self.categories:
            (self.images_path / category).mkdir(exist_ok=True)

        # Create metadata file if doesn't exist
        if not self.metadata_file.exists():
            self._save_metadata({cat: {} for cat in self.categories})

        print(f"Storage initialized at: {self.base_path.absolute()}")

    def _save_metadata(self, data: dict):
        """Save metadata to JSON file"""
        with open(self.metadata_file, 'w', encoding='utf-8') as f:
            json.dump(data, f, indent=2, ensure_ascii=False)

    def _load_metadata(self) -> dict:
        """Load metadata from JSON file"""
        try:
            with open(self.metadata_file, 'r', encoding='utf-8') as f:
                return json.load(f)
        except (json.JSONDecodeError, FileNotFoundError):
            return {cat: {} for cat in self.categories}

    def save_image(self, image_id: str, category: str, image_data: bytes, metadata: dict):
        """
        Save image to disk and update metadata

        Args:
            image_id: Unique image identifier
            category: Category folder (manual, suspected, etc.)
            image_data: Raw image bytes
            metadata: Image metadata (timestamp, red_percentage, etc.)
        """
        # Save image file
        image_path = self.images_path / category / f"{image_id}.jpg"
        with open(image_path, 'wb') as f:
            f.write(image_data)

        # Update metadata
        all_metadata = self._load_metadata()
        if category not in all_metadata:
            all_metadata[category] = {}

        # Don't store base64 in metadata, just file reference
        metadata_copy = metadata.copy()
        metadata_copy['file_path'] = str(image_path.relative_to(self.base_path))
        if 'image' in metadata_copy:
            del metadata_copy['image']  # Remove base64 data

        all_metadata[category][image_id] = metadata_copy
        self._save_metadata(all_metadata)

        print(f"Saved {category}/{image_id}.jpg ({len(image_data)} bytes)")

    def get_image(self, image_id: str, category: str) -> Optional[dict]:
        """Get image data and metadata"""
        # Load metadata
        all_metadata = self._load_metadata()
        if category not in all_metadata or image_id not in all_metadata[category]:
            return None

        metadata = all_metadata[category][image_id].copy()

        # Load image file
        image_path = self.base_path / metadata['file_path']
        if not image_path.exists():
            return None

        with open(image_path, 'rb') as f:
            image_data = f.read()

        # Add base64 encoded image to response
        metadata['image'] = base64.b64encode(image_data).decode('utf-8')

        return metadata

    def get_all_images(self) -> dict:
        """Get all images with their data"""
        all_metadata = self._load_metadata()
        result = {cat: {} for cat in self.categories}

        for category in self.categories:
            if category in all_metadata:
                for image_id in all_metadata[category]:
                    img = self.get_image(image_id, category)
                    if img:
                        result[category][image_id] = img

        return result

    def delete_image(self, image_id: str, category: str) -> bool:
        """Delete image file and metadata"""
        all_metadata = self._load_metadata()

        if category not in all_metadata or image_id not in all_metadata[category]:
            return False

        # Delete image file
        metadata = all_metadata[category][image_id]
        image_path = self.base_path / metadata['file_path']

        if image_path.exists():
            image_path.unlink()

        # Remove from metadata
        del all_metadata[category][image_id]
        self._save_metadata(all_metadata)

        print(f"Deleted {category}/{image_id}.jpg")
        return True

    def move_image(self, image_id: str, from_category: str, to_category: str) -> bool:
        """Move image from one category to another"""
        # Load metadata
        all_metadata = self._load_metadata()

        if from_category not in all_metadata or image_id not in all_metadata[from_category]:
            return False

        # Get old metadata
        old_metadata = all_metadata[from_category][image_id]
        old_path = self.base_path / old_metadata['file_path']

        if not old_path.exists():
            return False

        # New path
        new_path = self.images_path / to_category / f"{image_id}.jpg"

        # Move file
        old_path.rename(new_path)

        # Update metadata
        new_metadata = old_metadata.copy()
        new_metadata['file_path'] = str(new_path.relative_to(self.base_path))
        new_metadata['category'] = to_category

        # Remove from old category
        del all_metadata[from_category][image_id]

        # Add to new category
        if to_category not in all_metadata:
            all_metadata[to_category] = {}
        all_metadata[to_category][image_id] = new_metadata

        self._save_metadata(all_metadata)

        print(f"Moved {image_id} from {from_category} to {to_category}")
        return True

    def cleanup_expired_images(self):
        """Clean up images that should have been auto-deleted (recovery mechanism)"""
        all_metadata = self._load_metadata()
        now = datetime.now()
        deleted_count = 0

        for category in ['live', 'captured']:
            if category not in all_metadata:
                continue

            to_delete = []
            for image_id, metadata in all_metadata[category].items():
                if not metadata.get('auto_delete', False):
                    continue

                # Check if expired (4 minutes = 240 seconds)
                timestamp = datetime.fromisoformat(metadata['timestamp'])
                age_seconds = (now - timestamp).total_seconds()

                if age_seconds > 240:  # 4 minutes
                    to_delete.append(image_id)

            # Delete expired images
            for image_id in to_delete:
                if self.delete_image(image_id, category):
                    deleted_count += 1

        if deleted_count > 0:
            print(f"Cleaned up {deleted_count} expired images")

        return deleted_count
