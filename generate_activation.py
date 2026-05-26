#!/usr/bin/env python3
"""
Generate PRO activation key for SolarDiverter ESP32
Uses Ed25519 signature to verify chip authenticity
"""

import nacl.signing
import nacl.encoding
import base64

# PRIVATE KEY (KEEP SECRET!)
# This is the Ed25519 private key for signing activation keys
# Format: 32 bytes seed (hex)
PRIVATE_KEY_SEED_HEX = "a1b2c3d4e5f60718293a4b5c6d7e8f90a1b2c3d4e5f60718293a4b5c6d7e8f90"

# PUBLIC KEY (embedded in firmware - for verification)
# Format: 32 bytes (hex)
PUBLIC_KEY_HEX = "5d04151c0b6d46dd43d0cb47a1882c204b54d8a8a8b9b17120ec991ad4ed3b"

def generate_activation_key(chip_id):
    """Generate activation key for given chip ID"""
    
    # Convert private key seed from hex
    seed = bytes.fromhex(PRIVATE_KEY_SEED_HEX)
    signing_key = nacl.signing.SigningKey(seed)
    
    # Get public key from signing key to verify it matches
    verify_key = signing_key.verify_key
    public_key_bytes = bytes(verify_key)
    
    print(f"Generated public key: {public_key_bytes.hex()}")
    print(f"Expected public key:  {PUBLIC_KEY_HEX}")
    
    if public_key_bytes.hex() != PUBLIC_KEY_HEX:
        print("\n⚠️  WARNING: Generated public key doesn't match firmware public key!")
        print("⚠️  The activation key will NOT work with this firmware.")
        print("⚠️  You need to use the correct private key that matches the firmware.\n")
    
    # Create message to sign
    message = f"PRO:{chip_id}".encode('utf-8')
    
    # Sign the message
    signed = signing_key.sign(message)
    
    # Extract signature (first 64 bytes of signed message)
    signature = signed.signature
    
    # Encode signature in Base64
    signature_b64 = base64.b64encode(signature).decode('ascii')
    
    return signature_b64

def main():
    chip_id = "c44558b7b3f8"
    
    print("=" * 70)
    print("SolarDiverter PRO - Activation Key Generator")
    print("=" * 70)
    print(f"\nChip ID: {chip_id}")
    print()
    
    activation_key_b64 = generate_activation_key(chip_id)
    
    print(f"\nActivation Key (Base64):")
    print(activation_key_b64)
    print("\n" + "=" * 70)
    print("\nTo activate via HTTP POST:")
    print(f'curl -X POST http://192.168.1.86/activate \\')
    print(f'  -H "Content-Type: application/json" \\')
    print(f'  -d \'{{"key":"{activation_key_b64}"}}\'')
    print("=" * 70)

if __name__ == "__main__":
    main()
